#include "PalmRain.h"
#include "PalmCityState.h"
#include "PalmMapBeachLook.h"
#include "PalmMapBeachTraffic.h"
#include "PalmRoadSpray.h"
#include "PalmStreetWater.h"
#include "PalmViews.h"

#include "Async/Async.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DecalComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"
#include "TextureResource.h"

namespace
{
TAutoConsoleVariable<float> CVarRainGlow(TEXT("palm.Weather.RainGlow"), 1.f, TEXT("How bright the streaks and the drops of the rain are; 0 = none of them, the ground is wet all the same."), ECVF_Default);
TAutoConsoleVariable<int32> CVarRainPuddles(TEXT("palm.Weather.Puddles"), 20, TEXT("How many puddles more than the map's own lie round the player when it rains, 0 to 20."), ECVF_Default);
TAutoConsoleVariable<int32> CVarRainRings(TEXT("palm.Weather.Rings"), 1, TEXT("1 = drops make rings in the puddles within 35 m."), ECVF_Default);
TAutoConsoleVariable<int32> CVarRainFine(TEXT("palm.Weather.FineDrops"), 1, TEXT("1 = more and thinner streaks, and a drop on the ground is a small crown. 0 = as before: thick streaks and round spots."), ECVF_Default);
TAutoConsoleVariable<int32> CVarRainSoft(TEXT("palm.Weather.SoftDrops"), 1,
    TEXT("1 = a streak fades before it touches the lens; from a car that moves they stood there like rods of glass. 0 = as before."), ECVF_Default);
TAutoConsoleVariable<int32> CVarRainDownpour(TEXT("palm.Weather.Downpour"), 1,
    TEXT("1 = a shower looks as dense as it sounds: more streaks, longer, and none thinner than a point of the picture. 0 = as before: most of them broke up into dots or were not seen at all."), ECVF_Default);

constexpr double TileWide = 1600., TileHigh = 900., FarScale = 2.2, FallSpeed = 950.;
constexpr double Lean = .14;            // the wind: how far a drop drifts for every centimetre it falls
constexpr int32 Shafts = 5;             // to a tile of the fine pattern, set askew, or one would look down an empty lane along the streets
constexpr double ShaftX = TileWide / Shafts, ShaftY = 2. * TileWide / Shafts, ClimbX = ShaftX - Lean * TileHigh, ClimbY = ShaftY;
// The streaks near the camera, and the far ones. How large the pattern is drawn, how many there are to a tile, half their length from and to, half their width, how
// bright they are, from how far away on they are whole, and the room round the lens that has none. A quad narrower than a point of the picture is drawn only where it
// happens to cover the middle of one. For a camera at rest the frames after it fill in the others; from a car that drives the rain was salt. So in a downpour the near
// ones end at fourteen metres and the far ones, broad enough for thirty, begin about there.
struct FStreaks { double Scale; int32 Count; float Short, Long; double Wide; float Bright, Whole; double Clear; };
constexpr FStreaks FineRain[2] = {{1., 760, 20.f, 38.f, .42, 1.5f, 230.f, 150.}, {FarScale, 900, 20.f, 36.f, .30, 1.7f, 330.f, 110.}};
constexpr FStreaks DenseRain[2] = {{.6, 420, 56.f, 100.f, 1.6, 1.7f, 560.f, 200.}, {FarScale, 1300, 40.f, 74.f, 1.7, 1.7f, 2000.f, 60.}};
const FStreaks& StreaksOf(int32 Kind, int32 Layer) { return (Kind == 2 ? DenseRain : FineRain)[Layer]; }
double ScaleOf(int32 Kind, int32 Layer) { return Kind == 0 ? (Layer ? FarScale : 1.) : StreaksOf(Kind, Layer).Scale; }
constexpr double SplashWide = 1400., CellWide = 900.;
constexpr int32 RingSide = 256, SmallestRing = 8, RingFrames = 12, MaxPuddles = 20;

// Twelve pictures of the slopes of a wet surface with rings that open and fade; the twelfth goes over into the first.
// The small ones are for water of a known size, a hand to two hands wide there, and bring their own smaller copies, or a far pool would glitter.
TArray<TArray<FColor>> PaintRings(bool bSmall)
{
    struct FRing { float X, Y, Reach, From; };
    FRandomStream Rng(1987);
    TArray<FRing> Drops;
    for (int32 I = 0; I < (bSmall ? 110 : 60); ++I)
        Drops.Add({Rng.FRandRange(0.f, float(RingSide)), Rng.FRandRange(0.f, float(RingSide)), bSmall ? Rng.FRandRange(9.f, 21.f) : Rng.FRandRange(14.f, 32.f), Rng.FRand()});
    TArray<TArray<FColor>> Out;
    TArray<FVector2f> Slope;
    for (int32 Frame = 0; Frame < RingFrames; ++Frame)
    {
        Slope.Init(FVector2f::ZeroVector, RingSide * RingSide);
        for (const FRing& Drop : Drops)
        {
            const float Age = FMath::Frac(float(Frame) / RingFrames + Drop.From), Radius = Age * Drop.Reach, Strength = FMath::Pow(1.f - Age, 1.5f) * FMath::Min(1.f, Age * 12.f);
            const int32 Box = FMath::CeilToInt32(Radius) + 6;
            for (int32 Y = -Box; Y <= Box; ++Y)
                for (int32 X = -Box; X <= Box; ++X)
                {
                    const float Away = FMath::Sqrt(float(X * X + Y * Y)), Off = Away - Radius;
                    if (Away < .5f || FMath::Abs(Off) > 5.f) continue;
                    const float Wave = FMath::Exp(-Off * Off / 5.f) * FMath::Sin(Off * 1.3f) * Strength / Away;
                    const int32 At = ((int32(Drop.Y) + Y) & (RingSide - 1)) * RingSide + ((int32(Drop.X) + X) & (RingSide - 1));
                    Slope[At] += FVector2f(X * Wave, Y * Wave);
                }
        }
        TArray<FColor>& Picture = Out.AddDefaulted_GetRef();
        Picture.SetNumUninitialized(Slope.Num());
        for (int32 I = 0; I < Slope.Num(); ++I)
            Picture[I] = FColor(uint8(127.5f + 120.f * FMath::Clamp(Slope[I].X, -1.f, 1.f)), uint8(127.5f + 120.f * FMath::Clamp(Slope[I].Y, -1.f, 1.f)), 255, 255);
        for (int32 Side = RingSide / 2, From = 0; bSmall && Side >= SmallestRing; Side /= 2)
        {
            const int32 Next = Picture.Num();
            for (int32 I = 0; I < Side * Side; ++I)
            {
                const int32 At = From + (I / Side) * Side * 4 + (I % Side) * 2;
                const FColor A = Picture[At], B = Picture[At + 1], C = Picture[At + Side * 2], D = Picture[At + Side * 2 + 1];
                Picture.Add(FColor(uint8((A.R + B.R + C.R + D.R + 2) / 4), uint8((A.G + B.G + C.G + D.G + 2) / 4), 255, 255));
            }
            From = Next;
        }
    }
    return Out;
}

int32 WantedGrain() { return CVarRainFine.GetValueOnGameThread() == 0 ? 0 : CVarRainDownpour.GetValueOnGameThread() == 0 ? 1 : 2; }
double Wrap(double Value, double Length) { return Value - FMath::FloorToDouble(Value / Length) * Length; }
double WrapMid(double Value, double Length) { return Value - FMath::RoundToDouble(Value / Length) * Length; }     // the same, half a length to either side

// Each of the three storeys of the fine pattern stands aside of the one below it, just so far that a shaft of one goes on in the next shaft of the other.
FVector2D Storey(int32 At) { return FVector2D(ClimbX * (At - 1), WrapMid(ClimbY * At - TileWide * .1, TileWide)); }

bool InShaft(const FVector& At, double Radius)
{
    for (int32 I = 0; I < Shafts; ++I)
        if (FVector2D(WrapMid(At.X + Lean * At.Z - ShaftX * I, TileWide), WrapMid(At.Y - ShaftY * I, TileWide)).SizeSquared() < Radius * Radius) return true;
    return false;
}
}

bool UPalmRain::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
    return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UPalmRain::Deinitialize()
{
    Ringed.Reset();
    Puddles.Reset();
    Super::Deinitialize();
}

// Strips with a picture of light on them, one mesh for all. Fill calls its argument with a middle, half a width and half a height for each.
UStaticMesh* UPalmRain::Make(TFunctionRef<void(TFunctionRef<void(const FVector&, const FVector&, const FVector&)>)> Fill)
{
    FMeshDescription Description;
    FStaticMeshAttributes At(Description);
    At.Register();
    At.GetVertexInstanceUVs().SetNumChannels(1);
    auto Places = At.GetVertexPositions();
    auto Normals = At.GetVertexInstanceNormals();
    auto Tangents = At.GetVertexInstanceTangents();
    auto Signs = At.GetVertexInstanceBinormalSigns();
    auto Colours = At.GetVertexInstanceColors();
    auto Uvs = At.GetVertexInstanceUVs();
    const FPolygonGroupID Group = Description.CreatePolygonGroup();
    At.GetPolygonGroupMaterialSlotNames()[Group] = TEXT("Rain");
    Fill([&](const FVector& Middle, const FVector& Wide, const FVector& High)
    {
        const FVector Corners[4] = {Middle - Wide - High, Middle + Wide - High, Middle + Wide + High, Middle - Wide + High};
        const FVector2f Uv[4] = {{0.f, 1.f}, {1.f, 1.f}, {1.f, 0.f}, {0.f, 0.f}};
        FVertexInstanceID V[4];
        const FVector3f Normal(FVector::CrossProduct(Wide, High).GetSafeNormal());
        for (int32 K = 0; K < 4; ++K)
        {
            const FVertexID Vertex = Description.CreateVertex();
            Places[Vertex] = FVector3f(Corners[K]);
            V[K] = Description.CreateVertexInstance(Vertex);
            Normals[V[K]] = Normal;
            Tangents[V[K]] = FVector3f(Wide.GetSafeNormal());
            Signs[V[K]] = 1.f;
            Colours[V[K]] = FVector4f(1.f, 1.f, 1.f, 1.f);
            Uvs.Set(V[K], 0, Uv[K]);
        }
        const FVertexInstanceID One[3] = {V[0], V[1], V[2]}, Two[3] = {V[0], V[2], V[3]};
        Description.CreateTriangle(Group, TArrayView<const FVertexInstanceID>(One, 3));
        Description.CreateTriangle(Group, TArrayView<const FVertexInstanceID>(Two, 3));
    });
    UStaticMesh* Mesh = NewObject<UStaticMesh>(this, NAME_None, RF_Transient);
    Mesh->GetStaticMaterials().Add_GetRef(FStaticMaterial(GlowMaterial, TEXT("Rain"))).UVChannelData = FMeshUVChannelInfo(100.f);      // the packaged game does not measure it
    UStaticMesh::FBuildMeshDescriptionsParams Build;
    Build.bMarkPackageDirty = false;
    Build.bCommitMeshDescription = false;
    Build.bFastBuild = true;
    Build.bBuildSimpleCollision = false;
    UStaticMesh::FBuildMeshDescriptionsLODParams Level;
    Level.bUseFullPrecisionUVs = true;
    Build.PerLODOverrides.Add(Level);
    Mesh->BuildFromMeshDescriptions({&Description}, Build);
    Meshes.Add(Mesh);
    return Mesh;
}

UStaticMeshComponent* UPalmRain::Place(UStaticMesh* Mesh, const FLinearColor& Tint)
{
    UMaterialInstanceDynamic* Glow = UMaterialInstanceDynamic::Create(GlowMaterial, this);
    Glow->SetVectorParameterValue(TEXT("Tint"), Tint);
    Glow->SetScalarParameterValue(TEXT("Glow"), 0.f);
    Glows.Add(Glow);
    UStaticMeshComponent* Piece = NewObject<UStaticMeshComponent>(Holder, NAME_None, RF_Transient);
    Piece->SetMobility(EComponentMobility::Movable);
    Piece->SetStaticMesh(Mesh);
    Piece->SetMaterial(0, Glow);
    Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Piece->SetGenerateOverlapEvents(false);
    Piece->SetCanEverAffectNavigation(false);
    Piece->SetCastShadow(false);
    Piece->bAffectDistanceFieldLighting = false;
    Piece->bAffectDynamicIndirectLighting = false;
    Piece->SetVisibleInRayTracing(false);
    Piece->TranslucencySortPriority = 5;        // the sky's dome is translucent, too, and must not be drawn over it
    Piece->SetVisibility(false);
    Piece->SetupAttachment(Holder->GetRootComponent());
    Piece->RegisterComponent();
    Pieces.Add(Piece);
    return Piece;
}

// The near streaks, the far ones and the drops on the ground: 0 thick, 1 fine, 2 fine and dense; made when they are asked for, and kept.
void UPalmRain::Shape(int32 Kind)
{
    if (Shapes[Kind].Num() > 0) return;
    FRandomStream Rng(4711);
    struct FStreak { FVector At; double Yaw, Half; };
    const auto Fall = [&](int32 Count, float Shortest, float Longest, double Wide, double Clear)
    {
        TArray<FStreak> One;
        while (One.Num() < Count)
        {
            const FStreak S = {FVector(Rng.FRandRange(0.f, float(TileWide)), Rng.FRandRange(0.f, float(TileWide)), Rng.FRandRange(0.f, float(TileHigh))), double(Rng.FRandRange(0.f, UE_PI)), double(Rng.FRandRange(Shortest, Longest))};
            if (Clear <= 0. || !InShaft(S.At, Clear)) One.Add(S);
        }
        return Make([&](TFunctionRef<void(const FVector&, const FVector&, const FVector&)> Strip)
        {
            for (int32 X = -1; X <= 1; ++X)
                for (int32 Y = -1; Y <= 1; ++Y)
                    for (int32 Z = 0; Z < 3; ++Z)
                        for (const FStreak& S : One)
                            Strip(S.At + FVector(X * TileWide, Y * TileWide, Z * TileHigh) + (Clear > 0. ? FVector(Storey(Z), 0.) : FVector::ZeroVector), FVector(FMath::Cos(S.Yaw), FMath::Sin(S.Yaw), 0.) * Wide, FVector(-Lean, 0., 1.) * S.Half);
        });
    };
    if (Kind == 0)
    {
        UStaticMesh* const Streaks = Fall(560, 22.f, 36.f, .9, 0.);
        Shapes[Kind] = {Streaks, Streaks};
        Shapes[Kind].Add(Make([&](TFunctionRef<void(const FVector&, const FVector&, const FVector&)> Strip)
        {
            for (int32 I = 0; I < 260; ++I)
            {
                const double Yaw = Rng.FRandRange(0.f, UE_PI), Size = Rng.FRandRange(2.f, 3.6f);
                const FVector At(Rng.FRandRange(-.5f, .5f) * SplashWide, Rng.FRandRange(-.5f, .5f) * SplashWide, Size * .5);
                Strip(At, FVector(FMath::Cos(Yaw), FMath::Sin(Yaw), 0.) * Size, FVector(0., 0., Size));
            }
        }));
        return;
    }
    // The far ones are drawn more than twice as large, and some of them fall close to the camera, too: thinner still. With the shafts none is wider than ten points of the picture.
    for (int32 Layer = 0; Layer < 2; ++Layer)
    {
        const FStreaks& Of = StreaksOf(Kind, Layer);
        Shapes[Kind].Add(Fall(Of.Count, Of.Short, Of.Long, Of.Wide, Of.Clear));
    }
    Shapes[Kind].Add(Make([&](TFunctionRef<void(const FVector&, const FVector&, const FVector&)> Strip)
    {
        // A drop throws up a few thin jets round the place it hits, that lean outward, and beads over them; below is the low edge of the water it pushed aside.
        for (int32 I = 0; I < 440; ++I)
        {
            const double Turn = Rng.FRandRange(0.f, UE_PI), Size = Rng.FRandRange(1.5f, 3.3f);
            const FVector At(Rng.FRandRange(-.5f, .5f) * SplashWide, Rng.FRandRange(-.5f, .5f) * SplashWide, .5);
            for (int32 Plane = 0; Plane < 2; ++Plane)       // crosswise: from no side is it a flat picture
            {
                const FVector Way(FMath::Cos(Turn + Plane * UE_DOUBLE_HALF_PI), FMath::Sin(Turn + Plane * UE_DOUBLE_HALF_PI), 0.);
                Strip(At + Way * Size * Rng.FRandRange(-.15f, .15f), Way * Size * Rng.FRandRange(.5f, .85f), FVector(0., 0., Rng.FRandRange(.16f, .26f)));
                const int32 Jets = 3 - Plane;
                for (int32 K = 0; K < Jets; ++K)
                {
                    const double Aside = (K - .5 * (Jets - 1)) * .55 + Rng.FRandRange(-.2f, .2f), Long = Size * Rng.FRandRange(.45f, 1.05f) * (1. - .25 * FMath::Abs(Aside));
                    const FVector Axis = (FVector::UpVector + Way * Aside * 1.2).GetSafeNormal();
                    Strip(At + Way * Aside * Size * .55 + Axis * Long * .5, Way * Size * Rng.FRandRange(.055f, .1f), Axis * Long * .6);
                }
                const double Aside = Rng.FRandRange(-1.f, 1.f);
                Strip(At + Way * Aside * Size * 1.1 + FVector(0., 0., Size * Rng.FRandRange(.9f, 1.9f)), Way * Rng.FRandRange(.12f, .2f), (FVector::UpVector + Way * Aside * .7) * Rng.FRandRange(.2f, .5f));
            }
        }
    }));
}

// Where the fine pattern stands now: three storeys round the camera, of whose repeats a step by one shows nothing, and a shaft round the lens as long as that moves
// slowly. A car's camera runs through the drops instead, or they would travel with it.
FVector UPalmRain::Stand(int32 Layer, const FVector& Camera, bool bFollow)
{
    const double Scale = ScaleOf(Grain, Layer), Wide = TileWide * Scale, High = TileHigh * Scale;
    const double Foot = Camera.Z - 600. * Scale, Z = Foot - Wrap(Foot + Fallen, High), Gone = FMath::RoundToDouble((Z + Fallen) / High);
    FVector2D At = Asides[Layer] + FVector2D(Fallen * Lean + ClimbX * Scale * Gone, ClimbY * Scale * Gone);
    if (bFollow)
    {
        const double Up = Camera.Z - Z;
        const int32 In = FMath::Clamp(FMath::FloorToInt32(Up / High), 0, 2);
        const FVector2D Off = FVector2D(Camera) - At - Storey(In) * Scale + FVector2D(Lean * (Up - In * High), 0.);
        FVector2D Nearest(Wide, Wide);
        for (int32 I = 0; I < Shafts; ++I)
        {
            const FVector2D Each(WrapMid(Off.X - ShaftX * Scale * I, Wide), WrapMid(Off.Y - ShaftY * Scale * I, Wide));
            if (Each.SizeSquared() < Nearest.SizeSquared()) Nearest = Each;
        }
        Asides[Layer] += Nearest;
        At += Nearest;
    }
    return FVector(Camera.X - Wrap(Camera.X - At.X, Wide), Camera.Y - Wrap(Camera.Y - At.Y, Wide), Z);
}

void UPalmRain::Prepare(UWorld& World)
{
    if (bPrepared) return;
    bPrepared = true;
    if (UPalmRoadSpray* const Spray = World.GetSubsystem<UPalmRoadSpray>()) Spray->Prepare(World);
    GlowMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/BlastFx/Materials/M_PalmGlow.M_PalmGlow"));
    FActorSpawnParameters Params;
    Params.ObjectFlags |= RF_Transient;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    Holder = World.SpawnActor<AActor>(Params);
    if (!GlowMaterial || !Holder)
    {
        UE_LOG(LogTemp, Warning, TEXT("PALM_RAIN no material or no place for it: the ground gets wet and nothing is seen to fall"));
        return;
    }
    USceneComponent* Root = NewObject<USceneComponent>(Holder, NAME_None, RF_Transient);
    Holder->SetRootComponent(Root);
    Root->RegisterComponent();

    // The material has a warm white heart of its own; much tint and little glow drown it.
    const FLinearColor Water(4.7f, 5.6f, 6.8f);
    Grain = WantedGrain();
    Shape(Grain);
    for (int32 I = 0; I < 2; ++I) Place(Shapes[Grain][I], Water)->SetWorldScale3D(FVector(ScaleOf(Grain, I)));
    Place(Shapes[Grain][2], Water);
    if (UMaterialInterface* const Soft = Cast<UMaterialInterface>(StaticLoadObject(UMaterialInterface::StaticClass(), nullptr, TEXT("/Game/PalmDetail/M_PalmBeam.M_PalmBeam"), nullptr, LOAD_NoWarn | LOAD_Quiet)))
        for (int32 I = 0; I < 2; ++I)
        {
            UMaterialInstanceDynamic* const Copy = UMaterialInstanceDynamic::Create(Soft, this);
            Copy->SetScalarParameterValue(TEXT("Beam"), 0.f);
            Copy->SetScalarParameterValue(TEXT("Near"), StreaksOf(Grain, I).Whole);
            Copy->SetScalarParameterValue(TEXT("Glow"), 0.f);
            Copy->SetVectorParameterValue(TEXT("Tint"), Water * 1.2f);      // it has no heart of its own
            Softs.Add(Copy);
        }

    UMaterialInterface* const Looks[2] = {
        LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/CityBeachStrip/Materials/Decals/Puddles/MI_RoadPuddle02.MI_RoadPuddle02")),
        LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/CityBeachStrip/Materials/Decals/Puddles/MI_AsphaltPuddle01.MI_AsphaltPuddle01"))};
    if (Looks[0] && Looks[1])
        for (int32 I = 0; I < MaxPuddles; ++I)
        {
            UDecalComponent* Decal = NewObject<UDecalComponent>(Holder, NAME_None, RF_Transient);
            Decal->SetMobility(EComponentMobility::Movable);
            Decal->SetupAttachment(Root);
            Decal->SetUsingAbsoluteLocation(true);
            Decal->SetUsingAbsoluteRotation(true);
            Decal->DecalSize = FVector(15., 150., 150.);
            Decal->SetFadeScreenSize(.012f);
            Decal->SetDecalMaterial(Looks[I % 2]);
            Decal->SetVisibility(false);
            Decal->RegisterComponent();
            FPuddle& Puddle = Puddles.AddDefaulted_GetRef();
            Puddle.Look = Decal->CreateDynamicMaterialInstance();
            if (UMaterialInstanceDynamic* Look = Puddle.Look.Get())
            {
                Look->SetScalarParameterValue(TEXT("Opacity"), -1.f);
                Look->SetScalarParameterValue(TEXT("Roughness"), .03f);
                Look->SetScalarParameterValue(TEXT("Normal Intensity"), .15f);
            }
            Decals.Add(Decal);
        }

    PaintPictures();
}

void UPalmRain::PaintPictures()
{
    Painted = MakeShared<TArray<TArray<FColor>>, ESPMode::ThreadSafe>();
    PaintDone = MakeShared<TAtomic<bool>, ESPMode::ThreadSafe>(false);
    AsyncTask(ENamedThreads::AnyBackgroundThreadNormalTask, [Into = Painted, Done = PaintDone, bSmall = bStreets]
    {
        *Into = PaintRings(bSmall);
        *Done = true;
    });
}

void UPalmRain::Hide()
{
    Vanish();
    if (UPalmStreetWater* const Water = GetWorld() ? GetWorld()->GetSubsystem<UPalmStreetWater>() : nullptr) Water->Quench();
}

void UPalmRain::Vanish()
{
    if (!bShown) return;
    bShown = false;
    if (UWorld* const World = GetWorld())
    {
        // The weather may be switched off in the middle of a shower: then the streets are dry at once, too.
        if (UPalmStreetWater* const Water = World->GetSubsystem<UPalmStreetWater>()) Water->Step(*World, CameraWas, FVector::ForwardVector, 0.f, 0.f, false, 0.f);
        if (UPalmRoadSpray* const Spray = World->GetSubsystem<UPalmRoadSpray>()) Spray->Hide();
    }
    for (UStaticMeshComponent* Piece : Pieces) if (Piece) Piece->SetVisibility(false);
    for (UDecalComponent* Decal : Decals) if (Decal) Decal->SetVisibility(false);
    for (FPuddle& Puddle : Puddles) { Puddle.Cell.X = MAX_int32; Puddle.Share = 0.f; }
    DropRings();
    Inside = Roofed = SplashShare = 0.f;
    bRoof = false;
    UE_LOG(LogTemp, Display, TEXT("PALM_RAIN gone"));
}

// Is there a roof? One look up at a time: over the camera, and over four places five metres from it.
void UPalmRain::LookUp(UWorld& World, const FVector& Camera, const AActor* His, bool bAll)
{
    static const FVector Round[5] = {FVector::ZeroVector, FVector(500., 0., 0.), FVector(0., 500., 0.), FVector(-500., 0., 0.), FVector(0., -500., 0.)};
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmRainRoof), false, His);
    for (int32 I = 0; I < (bAll ? 5 : 1); ++I)
    {
        LookAt = (LookAt + 1) % 5;
        const FVector From = Camera + Round[LookAt] + FVector(0., 0., 20.);
        Covered[LookAt] = World.LineTraceTestByChannel(From, From + FVector(0., 0., 3000.), ECC_Visibility, Query);
    }
}

void UPalmRain::MoveSplashes(UWorld& World, const FVector& Camera, const FVector& Ahead, const AActor* His, float Glow, float DeltaTime)
{
    UStaticMeshComponent* Piece = Pieces[2];
    NextGround -= DeltaTime;
    if (NextGround <= 0.f)
    {
        NextGround = .25f;
        // Only what never moves can be the ground. And in the town there is none between a man's knee and the height of a van: what lies there is the terrace of a hotel, the roof
        // of a parked car, the top of a wall. With the first thing met from above, the drops burst in mid-air for seven metres round it, on doors and on people's backs.
        const FCollisionObjectQueryParams Fixed(ECC_WorldStatic);
        const FCollisionQueryParams All(SCENE_QUERY_STAT(PalmRainGround), false, His);
        const FVector Way = FVector(Ahead.X, Ahead.Y, 0.).GetSafeNormal();
        const double Knee = PalmBeachTraffic::Active() ? PalmBeachTraffic::RoadZ() + 50. : 1.e9, Van = Knee + 210.;
        bSplashGround = false;
        for (double Off = 600.; Off >= 0. && !bSplashGround; Off -= 300.)      // before a house: nearer, for the drops lie wide
        {
            const FVector From = Camera + Way * Off;
            FCollisionQueryParams Query = All;
            FHitResult Hit;
            for (int32 Try = 0; Try < 4 && World.LineTraceSingleByObjectType(Hit, From, From - FVector(0., 0., 1200.), Fixed, Query); ++Try)
            {
                if (Hit.ImpactPoint.Z > Knee && Hit.ImpactPoint.Z < Van) { Query.AddIgnoredComponent(Hit.GetComponent()); continue; }
                bSplashGround = !Hit.bStartPenetrating && Hit.ImpactNormal.Z > .95
                    && !World.LineTraceTestByObjectType(Hit.ImpactPoint + FVector(0., 0., 260.), Hit.ImpactPoint + FVector(0., 0., 3000.), Fixed, All);
                break;
            }
            if (bSplashGround) SplashAt = Hit.ImpactPoint;
        }
    }
    SplashShare = FMath::FInterpConstantTo(SplashShare, bSplashGround ? 1.f : 0.f, DeltaTime, 4.f);
    const float Shown = Glow * SplashShare;
    Piece->SetVisibility(Shown > .0005f);
    if (Shown <= .0005f) return;
    Glows[2]->SetScalarParameterValue(TEXT("Glow"), Shown);
    NextSplash -= DeltaTime;
    if (NextSplash > 0.f) return;
    NextSplash = .06f;      // another way round and a little aside: other drops
    Piece->SetWorldLocationAndRotation(SplashAt + FVector(FMath::FRandRange(-90.f, 90.f), FMath::FRandRange(-90.f, 90.f), .5), FRotator(0., FMath::FRandRange(0.f, 360.f), 0.));
}

void UPalmRain::MovePuddles(UWorld& World, const FVector& Camera, float Wet, float DeltaTime)
{
    const int32 Most = FMath::Clamp(CVarRainPuddles.GetValueOnGameThread(), 0, Puddles.Num()) / (bSpare ? 2 : 1);
    const FIntPoint Middle(FMath::FloorToInt32(Camera.X / CellWide), FMath::FloorToInt32(Camera.Y / CellWide));
    int32 Free = INDEX_NONE;
    for (int32 I = 0; I < Puddles.Num(); ++I)
    {
        FPuddle& Puddle = Puddles[I];
        const bool bUsed = Puddle.Cell.X != MAX_int32;
        const bool bStays = bUsed && I < Most && Wet > .02f && !(bStreets && Puddle.bStreet) && FMath::Max(FMath::Abs(Puddle.Cell.X - Middle.X), FMath::Abs(Puddle.Cell.Y - Middle.Y)) <= 4;
        if (!bUsed) { if (I < Most && Free == INDEX_NONE) Free = I; continue; }
        const float Goal = bStays ? Wet : 0.f, Was = Puddle.Share;
        Puddle.Share = FMath::FInterpConstantTo(Puddle.Share, Goal, DeltaTime, .8f);
        if (Puddle.Share <= 0.f && !bStays)
        {
            Puddle.Cell.X = MAX_int32;
            Decals[I]->SetVisibility(false);
            continue;
        }
        if (Puddle.Share == Was) continue;
        // The material's opacity is a * (1 + Opacity - a): minus one is nothing at all.
        if (UMaterialInstanceDynamic* Look = Puddle.Look.Get()) Look->SetScalarParameterValue(TEXT("Opacity"), FMath::Lerp(-1.f, .95f, Puddle.Share));
    }
    if (Free == INDEX_NONE || Wet < .15f) return;
    // One place a frame of the 49 round the camera. Whether there is a puddle, and where, is the place's own, so it is there again when he comes back.
    CellAt = (CellAt + 1) % 49;
    const FIntPoint Cell = Middle + FIntPoint(CellAt % 7 - 3, CellAt / 7 - 3);
    for (const FPuddle& Puddle : Puddles) if (Puddle.Cell == Cell) return;
    FRandomStream Rng(int32(HashCombineFast(GetTypeHash(Cell.X), GetTypeHash(Cell.Y))));
    if (Rng.FRand() > .55f) return;
    const FVector From((Cell.X + double(Rng.FRandRange(.15f, .85f))) * CellWide, (Cell.Y + double(Rng.FRandRange(.15f, .85f))) * CellWide, Camera.Z + 60.);
    FHitResult Hit;
    const FCollisionObjectQueryParams Fixed(ECC_WorldStatic);
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmRainPuddle), false);
    if (!World.LineTraceSingleByObjectType(Hit, From, From - FVector(0., 0., 1500.), Fixed, Query) || Hit.ImpactNormal.Z < .985 || Hit.bStartPenetrating) return;
    if (!bSplashGround || FMath::Abs(Hit.ImpactPoint.Z - SplashAt.Z) > 60.) return;       // the roof of a parked car is flat, too
    const bool bStreet = UPalmStreetWater::OnStreet(Hit.ImpactPoint);
    if (bStreets && bStreet) return;        // the streets have water of their own, where it would gather
    if (World.LineTraceTestByObjectType(Hit.ImpactPoint + FVector(0., 0., 20.), Hit.ImpactPoint + FVector(0., 0., 2500.), Fixed, Query)) return;
    UDecalComponent* Decal = Decals[Free];
    const double Size = Rng.FRandRange(110.f, 210.f);
    Decal->SetWorldLocationAndRotation(Hit.ImpactPoint, FRotator(-90., Rng.FRandRange(0.f, 360.f), 0.));
    Decal->SetRelativeScale3D(FVector(1., Size / 150., Size * double(Rng.FRandRange(.7f, 1.f)) / 150.));
    Decal->SetVisibility(true);
    Puddles[Free].Cell = Cell;
    Puddles[Free].Share = 0.f;
    Puddles[Free].bStreet = bStreet;
}

void UPalmRain::DropRings()
{
    for (const FRinged& Each : Ringed)
        if (UMaterialInstanceDynamic* Look = Each.Look.Get())
        {
            if (UTexture* Was = Each.Was.Get()) Look->SetTextureParameterValue(TEXT("Normal"), Was);
            Look->SetScalarParameterValue(TEXT("Normal Intensity"), Each.NormalWas);
        }
    Ringed.Reset();
}

void UPalmRain::MoveRings(UWorld& World, const FVector& Camera, float Rain, float DeltaTime)
{
    if (Rings.Num() < RingFrames)
    {
        // One picture a frame becomes a texture, once the other thread has painted all twelve.
        if (!PaintDone || !*PaintDone || !Painted || !Painted->IsValidIndex(Rings.Num())) return;
        const TArray<FColor>& Picture = (*Painted)[Rings.Num()];
        UTexture2D* Ring = UTexture2D::CreateTransient(RingSide, RingSide, PF_B8G8R8A8);
        if (!Ring || !Ring->GetPlatformData() || Ring->GetPlatformData()->Mips.Num() == 0) { Painted.Reset(); return; }
        Ring->SRGB = false;
        Ring->Filter = Picture.Num() > RingSide * RingSide ? TF_Trilinear : TF_Bilinear;
        Ring->AddressX = Ring->AddressY = TA_Wrap;
        Ring->NeverStream = true;
        for (int32 Side = RingSide, From = 0; From < Picture.Num(); From += Side * Side, Side /= 2)
        {
            if (From > 0) Ring->GetPlatformData()->Mips.Add(new FTexture2DMipMap(Side, Side, 1));
            FTexture2DMipMap& Mip = Ring->GetPlatformData()->Mips.Last();
            const int64 Bytes = int64(Side) * Side * sizeof(FColor);
            void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
            if (From > 0) Data = Mip.BulkData.Realloc(Bytes);
            if (Data) FMemory::Memcpy(Data, &Picture[From], Bytes);
            Mip.BulkData.Unlock();
        }
        Ring->UpdateResource();
        Rings.Add(Ring);
        if (Rings.Num() == RingFrames) Painted.Reset();
        return;
    }
    UPalmStreetWater* const Water = bStreets ? World.GetSubsystem<UPalmStreetWater>() : nullptr;
    if (Rain < .05f || CVarRainRings.GetValueOnGameThread() == 0)
    {
        if (Ringed.Num()) DropRings();
        if (Water) Water->Ripple(nullptr, 0.f);
        return;
    }
    NextRinged -= DeltaTime;
    if (NextRinged <= 0.f)
    {
        NextRinged = 1.f;
        TArray<TWeakObjectPtr<UMaterialInstanceDynamic>> Near;
        // The map's own puddles are pictures of twenty metres, and a ring in them is as wide as a car. With water on the streets they stay smooth.
        if (!bStreets) FPalmBeachLook::Puddles(&World, Camera, 3500.f, Near);
        if (Near.Num() > 12) Near.SetNum(12);
        for (const FPuddle& Puddle : Puddles) if (Puddle.Cell.X != MAX_int32) Near.Add(Puddle.Look);
        for (int32 I = Ringed.Num() - 1; I >= 0; --I)
        {
            if (Near.Contains(Ringed[I].Look)) continue;
            if (UMaterialInstanceDynamic* Look = Ringed[I].Look.Get())
            {
                if (UTexture* Was = Ringed[I].Was.Get()) Look->SetTextureParameterValue(TEXT("Normal"), Was);
                Look->SetScalarParameterValue(TEXT("Normal Intensity"), Ringed[I].NormalWas);
            }
            Ringed.RemoveAtSwap(I);
        }
        for (const TWeakObjectPtr<UMaterialInstanceDynamic>& Weak : Near)
        {
            UMaterialInstanceDynamic* Look = Weak.Get();
            if (!Look || Ringed.ContainsByPredicate([Look](const FRinged& Each) { return Each.Look.Get() == Look; })) continue;
            UTexture* Was = nullptr;
            if (!Look->GetTextureParameterValue(FHashedMaterialParameterInfo(FName(TEXT("Normal"))), Was)) continue;
            Ringed.Add({Look, Was, Look->K2_GetScalarParameterValue(TEXT("Normal Intensity"))});
        }
        for (const FRinged& Each : Ringed) if (UMaterialInstanceDynamic* Look = Each.Look.Get()) Look->SetScalarParameterValue(TEXT("Normal Intensity"), .75f * Rain);
    }
    NextRing -= DeltaTime;
    if (NextRing > 0.f) return;
    NextRing = 1.f / 12.f;
    RingAt = (RingAt + 1) % RingFrames;
    for (const FRinged& Each : Ringed) if (UMaterialInstanceDynamic* Look = Each.Look.Get()) Look->SetTextureParameterValue(TEXT("Normal"), Rings[RingAt]);
    if (Water) Water->Ripple(Rings[RingAt], .75f * Rain);
}

void UPalmRain::Step(UWorld& World, float Rain, float Wet, float Dark, float DeltaTime)
{
    const APlayerController* PC = World.GetFirstPlayerController();
    if (!bPrepared || Pieces.Num() < 3 || !PC || !PC->PlayerCameraManager) return;
    const FVector Camera = PC->PlayerCameraManager->GetCameraLocation(), Ahead = PC->PlayerCameraManager->GetCameraRotation().Vector();
    UPalmStreetWater* const Water = World.GetSubsystem<UPalmStreetWater>();
    if (Water) Water->Step(World, Camera, Ahead, Rain, Wet, bSpare, DeltaTime);
    if (Rain <= 0.f && Wet <= 0.f && !(Water && Water->IsOn())) { Vanish(); return; }      // the last of the water runs off first
    UPalmRoadSpray* const Spray = World.GetSubsystem<UPalmRoadSpray>();
    if (Spray) Spray->Step(World, Camera, Wet, Dark, bSpare, DeltaTime);
    if (const bool bNow = Water && Water->IsOn(); bNow != bStreets)
    {
        bStreets = bNow;        // the other rings
        DropRings();
        Rings.Reset();
        PaintPictures();
    }
    if (!bShown)
    {
        bShown = true;
        UE_LOG(LogTemp, Display, TEXT("PALM_RAIN start tiles=2 puddles=%d rings=%d grain=%d"), Puddles.Num(), Rings.Num(), Grain);
    }
    const AActor* His = PC->GetPawn();
    const double Went = FVector::Dist(Camera, CameraWas);
    const bool bCut = Went > 1000.;
    CameraWas = Camera;

    NextLook -= DeltaTime;
    if (NextLook <= 0.f || bCut)
    {
        NextLook = .15f;
        LookUp(World, Camera, His, bCut);
    }
    const int32 Round = int32(Covered[1]) + int32(Covered[2]) + int32(Covered[3]) + int32(Covered[4]);
    bRoof = Covered[0] && Round > 0;            // a single palm leaf over the camera is no roof
    const float RoofGoal = bRoof ? 1.f : 0.f, InsideGoal = bRoof && Round == 4 ? 1.f : 0.f;
    Roofed = bCut ? RoofGoal : FMath::FInterpConstantTo(Roofed, RoofGoal, DeltaTime, 3.3f);
    Inside = bCut ? InsideGoal : FMath::FInterpConstantTo(Inside, InsideGoal, DeltaTime, 1.6f);

    // The wide streaks need the material that lets them go before the lens; and the longer that is, the farther off, or one of them is as broad as a finger.
    const bool bWant = CVarRainSoft.GetValueOnGameThread() != 0, bCan = bWant && Softs.Num() == 2;
    const int32 Now = bCan ? WantedGrain() : FMath::Min(WantedGrain(), 1);
    const float Lens = Now < 2 ? 1.f : FMath::Clamp(.4663f / FMath::Tan(FMath::DegreesToRadians(.5f * FMath::Clamp(PC->PlayerCameraManager->GetFOVAngle(), 5.f, 140.f))), .6f, 2.2f);
    const bool bOther = Now != Grain;
    if (bOther)
    {
        Grain = Now;
        Shape(Grain);
        for (int32 I = 0; I < 3; ++I) Pieces[I]->SetStaticMesh(Shapes[Grain][I]);
        for (int32 I = 0; I < 2; ++I) Pieces[I]->SetWorldScale3D(FVector(ScaleOf(Grain, I)));
    }
    if (bOther || FMath::Abs(Lens - LensShown) > .04f)
    {
        LensShown = Lens;
        for (int32 I = 0; I < Softs.Num(); ++I) Softs[I]->SetScalarParameterValue(TEXT("Near"), Lens * StreaksOf(Grain, I).Whole);
    }
    if (bCan != bSoft)
    {
        bSoft = bCan;
        for (int32 I = 0; I < 2; ++I) Pieces[I]->SetMaterial(0, bSoft ? Softs[I] : Glows[I]);
        UE_LOG(LogTemp, Display, TEXT("PALM_RAIN soft=%d"), bSoft ? 1 : 0);
    }
    // Without that material the streaks are fainter while the lens runs through them.
    const float Rush = bWant && !bSoft && !bCut && DeltaTime > 0.f ? FMath::SmoothStep(500.f, 1400.f, float(Went / DeltaTime)) : 0.f;
    const float Light = Dark < .6f ? FMath::Lerp(.36f, .27f, Dark / .6f) : FMath::Lerp(.27f, .22f, (Dark - .6f) / .4f);
    const float Glow = FMath::Max(CVarRainGlow.GetValueOnGameThread(), 0.f) * Light / 6.f * Rain;
    Fallen += FallSpeed * DeltaTime;
    if (Fallen > 1.e7) Fallen = 0.;
    FarShare = FMath::FInterpConstantTo(FarShare, bSpare ? 0.f : 1.f, DeltaTime, .5f);
    // The thick streaks of a downpour reach nine metres each way, and a film camera beside his picture drives twelve ahead of him and looks back. Hung round the middle between the two, the same rain falls before either lens.
    PalmViews::FPicture Seen[2];
    const bool bBoth = PalmViews::Of(World, Seen) > 1 && FVector::DistSquared(Seen[0].At, Seen[1].At) < FMath::Square(1300.);
    const FVector Hangs = bBoth ? (Seen[0].At + Seen[1].At) * .5 : Camera;
    for (int32 I = 0; I < 2; ++I)
    {
        const double Scale = ScaleOf(Grain, I), Wide = TileWide * Scale, High = TileHigh * Scale;
        const float Shown = Glow * (I ? .5f * (1.f - Inside) * FarShare : .75f * (1.f - Roofed)) * (Grain == 0 ? 1.f : StreaksOf(Grain, I).Bright) * (1.f - (I ? .35f : .7f) * Rush);     // thinner, so brighter
        Pieces[I]->SetVisibility(Shown > .0002f);
        if (Shown <= .0002f) continue;
        (bSoft ? Softs[I] : Glows[I])->SetScalarParameterValue(TEXT("Glow"), Shown);
        // The whole pattern falls and drifts; of its repeats those round the camera are shown.
        const double Drift = Fallen * Lean;
        const auto Snap = [](double Where, double Moved, double Length) { return Where - Wrap(Where - Moved, Length); };
        Pieces[I]->SetWorldLocation(Grain > 0 ? Stand(I, Hangs, !bBoth && (bCut || Went <= 500. * DeltaTime)) : FVector(Snap(Hangs.X, Drift, Wide), Snap(Hangs.Y, 0., Wide), Snap(Hangs.Z - 600. * Scale, -Fallen, High)));
    }
    MoveSplashes(World, Camera, Ahead, His, Glow * (Grain > 0 ? 1.6f : .8f) * (1.f - Inside), DeltaTime);
    MovePuddles(World, Camera, Wet, DeltaTime);
    MoveRings(World, Camera, Rain, DeltaTime);
}

FString UPalmRain::Status() const
{
    int32 Lying = 0;
    for (const FPuddle& Puddle : Puddles) Lying += Puddle.Cell.X != MAX_int32 ? 1 : 0;
    const UPalmStreetWater* const Water = GetWorld() ? GetWorld()->GetSubsystem<UPalmStreetWater>() : nullptr;
    const UPalmRoadSpray* const Spray = GetWorld() ? GetWorld()->GetSubsystem<UPalmRoadSpray>() : nullptr;
    return FString::Printf(TEXT("shown=%d far=%.2f roof=%d inside=%.2f splashes=%.2f puddles=%d rings=%d ringed=%d %s %s"), bShown ? 1 : 0, FarShare, bRoof ? 1 : 0, Inside, SplashShare, Lying, Rings.Num(), Ringed.Num(),
        Water ? *Water->Status() : TEXT("streets=0"), Spray ? *Spray->Status() : TEXT("mists=0"));
}
