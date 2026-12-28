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
#include "Components/LocalLightComponent.h"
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
TAutoConsoleVariable<int32> CVarRainThreads(TEXT("palm.Rain.Fine"), 1,
    TEXT("1 = rain in layers: a few faint threads before the lens, many thin ones behind them, a veil far off; at night it shows round the lamps, and it leans with the gusts. 0 = the long streaks from before."), ECVF_Default);
TAutoConsoleVariable<int32> CVarRainLamps(TEXT("palm.Rain.Lamps"), 8, TEXT("Round how many lamps near the camera the rain is lit at night, 0 to 10; with palm.Rain.Fine only."), ECVF_Default);
TAutoConsoleVariable<int32> CVarRainRest(TEXT("palm.Rain.Rest"), 1, TEXT("1 = the rain round a lamp behind the camera is moved on in every eighth frame only. 0 = in every one, as before."), ECVF_Default);
TAutoConsoleVariable<int32> CVarRainSplash(TEXT("palm.Rain.Splash"), 1,
    TEXT("1 = a drop on the ground is a speck that is gone at once, and a ring opens after it; far off only glints are left. 0 = the crowns from before."), ECVF_Default);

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

// The finer rain. In the frame of a layer the drops fall straight down, and it is the frame that leans. Its pattern repeats after Tile to the sides and after High upward, there
// a little aside. Round: so many repeats to each side of the one with the camera in it; Below and Above: so many storeys. Short and Long: a whole thread; Thin and Thick: a whole
// strip, of whose width the light fills a third. At the distance it is made for, a strip is three to four points of the picture wide: narrower ones break up into dots.
struct FSpun { double Tile, High; int32 Round, Below, Above, Count; float Short, Long, Thin, Thick, Bright, Whole; double Speed; };
constexpr FSpun Spun[3] = {
    {600., 210., 1, 1, 2, 22, 15.f, 30.f, .50f, .90f, .42f, 540.f, 980.},
    {620., 170., 2, 1, 3, 216, 22.f, 42.f, 1.4f, 2.4f, .78f, 660.f, 940.},
    {1700., 320., 2, 1, 4, 150, 40.f, 76.f, 3.4f, 5.4f, .50f, 1700.f, 900.}};
const FLinearColor ThreadWater(5.6f, 6.7f, 8.2f);
constexpr double AsideX = .37, AsideY = .61;            // of a tile, from one storey to the next
// Round a lamp: how many threads, how long and wide, for a lamp up to 11, 24 and 55 metres away. All within HaloReach of its middle, which is a little under the lamp.
struct FHaloKind { double Until; int32 Count; float Short, Long, Thin, Thick; };
constexpr FHaloKind HaloKinds[3] = {{1100., 230, 20.f, 38.f, 1.4f, 2.3f}, {2400., 180, 32.f, 58.f, 3.0f, 4.6f}, {5500., 120, 56.f, 100.f, 6.0f, 9.0f}};
constexpr double HaloReach = 250., HaloFall = 95., HaloUnder = 50.;
// On the ground: a disc before the camera whose drops one can tell apart, and a wide one behind it that only glints. Where their middles lie, and how far they reach.
constexpr double NearDisc = 340., NearReach = 235., FarDisc = 1050., FarReach = 560., DripTime = .046;
constexpr int32 NearDrops = 130, Glints = 760, RingSides = 9;
constexpr float PhaseLight[5] = {.62f, .40f, .26f, .13f, .50f};

// Where on the picture of the spot, whose light is (1 - distance from its middle) to the power of 2.2, it is this bright.
float SpotAt(float Light) { return 1.f - FMath::Pow(FMath::Clamp(Light, 0.f, 1.f), 1.f / 2.2f); }
FVector2f Spot(float U, float V) { return FVector2f(.5f + .5f * U, .5f + .5f * V); }
// Which of them, from how far off one looks; the one that is there stays a little longer than that.
int32 HaloFor(double Away, int32 Now)
{
    const auto Until = [Now](int32 Kind) { return HaloKinds[Kind].Until * (Now == INDEX_NONE ? 1. : Now <= Kind ? 1.12 : .9); };
    return Away < Until(0) ? 0 : Away < Until(1) ? 1 : 2;
}
// Slow and never the same: a gust, -1 to 1.
double Gust(double Time, double Phase) { return .6 * FMath::Sin(.61 * Time + Phase) + .4 * FMath::Sin(1.47 * Time + 2.1 * Phase); }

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
    return Sew([&](FPut Put)
    {
        Fill([&Put](const FVector& Middle, const FVector& Wide, const FVector& High)
        {
            Put({Middle - Wide - High, Middle + Wide - High, Middle + Wide + High, Middle - Wide + High}, {{0.f, 1.f}, {1.f, 1.f}, {1.f, 0.f}, {0.f, 0.f}});
        });
    });
}

// The same with the four corners of each, and where on the picture they are.
UStaticMesh* UPalmRain::Sew(TFunctionRef<void(FPut)> Fill)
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
    Fill([&](const FVector (&Corners)[4], const FVector2f (&Uv)[4])
    {
        ++Quads;
        FVertexInstanceID V[4];
        const FVector Wide = Corners[1] - Corners[0];
        const FVector3f Normal(FVector::CrossProduct(Wide, Corners[3] - Corners[0]).GetSafeNormal());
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

// One layer of threads. Some have their light in the middle; the fainter ones have it at one end, like a drop that drags its own blur.
UStaticMesh* UPalmRain::Threads(int32 Layer)
{
    const FSpun& Of = Spun[Layer];
    struct FOne { FVector At, Up; double Yaw, Half, Wide; float From; bool bHead; };
    FRandomStream Rng(9203 + Layer);
    TArray<FOne> All;
    for (int32 I = 0; I < Of.Count; ++I)
    {
        const FVector At(Rng.FRandRange(0.f, float(Of.Tile)), Rng.FRandRange(0.f, float(Of.Tile)), Rng.FRandRange(0.f, float(Of.High)));
        const FVector Up = FVector(Rng.FRandRange(-.035f, .035f), Rng.FRandRange(-.035f, .035f), 1.);
        const float Light = .22f + .78f * FMath::Pow(Rng.FRand(), 1.5f), Broad = Rng.FRand();
        All.Add({At, Up, double(Rng.FRandRange(0.f, UE_PI)), .5 * Rng.FRandRange(Of.Short, Of.Long), .5 * FMath::Lerp(Of.Thin, Of.Thick, Broad * Broad), Layer == 0 || Light > .85f ? -1.f : SpotAt(Light), Rng.FRand() < .7f});
    }
    return Sew([&](FPut Put)
    {
        for (int32 Z = -Of.Below; Z <= Of.Above; ++Z)
            for (int32 X = -Of.Round; X <= Of.Round; ++X)
                for (int32 Y = -Of.Round; Y <= Of.Round; ++Y)
                    for (const FOne& S : All)
                    {
                        const FVector At(Wrap(S.At.X + Z * AsideX * Of.Tile, Of.Tile) + X * Of.Tile, Wrap(S.At.Y + Z * AsideY * Of.Tile, Of.Tile) + Y * Of.Tile, S.At.Z + Z * Of.High);
                        // The camera is anywhere in the middle tile: what is farther from all of it than from its sides is left out.
                        if (FVector2D(FMath::Max3(-At.X, At.X - Of.Tile, 0.), FMath::Max3(-At.Y, At.Y - Of.Tile, 0.)).SizeSquared() > FMath::Square(Of.Round * Of.Tile)) continue;
                        const FVector Wide = FVector(FMath::Cos(S.Yaw), FMath::Sin(S.Yaw), 0.) * S.Wide, High = S.Up * S.Half;
                        const float Low = S.bHead ? S.From : 1.f, Top = S.bHead ? 1.f : S.From;
                        // The end with the light in it is narrow, or it would look sawn off.
                        const double Foot = S.From > 0.f && S.bHead ? .35 : 1., Tip = S.From > 0.f && !S.bHead ? .35 : 1.;
                        Put({At - Wide * Foot - High, At + Wide * Foot - High, At + Wide * Tip + High, At - Wide * Tip + High}, {Spot(-1.f, Low), Spot(1.f, Low), Spot(1.f, Top), Spot(-1.f, Top)});
                    }
    });
}

// Threads round a lamp, the brighter the nearer to it.
UStaticMesh* UPalmRain::HaloMesh(int32 Size)
{
    const FHaloKind& Of = HaloKinds[Size];
    return Sew([&](FPut Put)
    {
        FRandomStream Rng(6067 + Size);
        for (int32 I = 0; I < Of.Count; ++I)
        {
            const FVector At = FVector(Rng.VRand()) * HaloReach * FMath::Pow(Rng.FRand(), .5f);
            const float Away = float(At.Size()), Light = (.35f + .65f * Rng.FRand()) / (1.f + FMath::Square(Away / 85.f)) * (1.f - FMath::SmoothStep(.6f, 1.f, Away / float(HaloReach)));
            if (Light < .02f) continue;
            const double Yaw = Rng.FRandRange(0.f, UE_PI);
            const FVector Wide = FVector(FMath::Cos(Yaw), FMath::Sin(Yaw), 0.) * .5 * Rng.FRandRange(Of.Thin, Of.Thick), High = FVector(Rng.FRandRange(-.03f, .03f), Rng.FRandRange(-.03f, .03f), 1.) * .5 * Rng.FRandRange(Of.Short, Of.Long);
            const float From = SpotAt(Light);
            Put({At - Wide * .35 - High, At + Wide * .35 - High, At + Wide + High, At - Wide + High}, {Spot(-1.f, From), Spot(1.f, From), Spot(1.f, 1.f), Spot(-1.f, 1.f)});
        }
    });
}

// What the same drops are on the ground one after the other: 0 a few jets not higher than a finger is thick, 1 to 3 a ring that opens and fades; and 4, far off, glints.
UStaticMesh* UPalmRain::DripMesh(int32 Phase)
{
    return Sew([&](FPut Put)
    {
        const auto Strip = [&Put](const FVector& At, const FVector& Wide, const FVector& High, float Light)
        {
            const float From = SpotAt(Light);
            Put({At - Wide - High, At + Wide - High, At + Wide + High, At - Wide + High}, {Spot(-1.f, From), Spot(1.f, From), Spot(1.f, 1.f), Spot(-1.f, 1.f)});
        };
        if (Phase == Phases)
        {
            FRandomStream Rng(2203);
            for (int32 I = 0; I < Glints; ++I)
            {
                const double Turn = Rng.FRandRange(0.f, UE_TWO_PI), Out = FarReach * FMath::Sqrt(Rng.FRand()), Yaw = Rng.FRandRange(0.f, UE_PI), High = Rng.FRandRange(.35f, .75f);
                const float Light = FMath::Pow(Rng.FRand(), 2.6f);
                if (Light > .02f) Strip(FVector(FMath::Cos(Turn) * Out, FMath::Sin(Turn) * Out, High), FVector(FMath::Cos(Yaw), FMath::Sin(Yaw), 0.) * Rng.FRandRange(.8f, 2.f), FVector(0., 0., High), Light);
            }
            return;
        }
        FRandomStream Places(3301);
        for (int32 I = 0; I < NearDrops; ++I)
        {
            const double Turn = Places.FRandRange(0.f, UE_TWO_PI), Out = NearReach * FMath::Sqrt(Places.FRand()), Size = Places.FRandRange(.55f, 1.25f);
            const FVector At(FMath::Cos(Turn) * Out, FMath::Sin(Turn) * Out, 0.);
            const float Light = Places.FRandRange(.25f, 1.f);
            const double Yaw = Places.FRandRange(0.f, UE_TWO_PI);
            if (Phase == 0)
            {
                FRandomStream Rng(I * 7 + 1);
                for (int32 K = 0; K < 3; ++K)
                {
                    const double Round = Yaw + K * 2.1 + Rng.FRandRange(-.4f, .4f), Long = Size * Rng.FRandRange(.5f, 1.1f);
                    const FVector Way(FMath::Cos(Round), FMath::Sin(Round), 0.), Axis = (FVector::UpVector + Way * Rng.FRandRange(.25f, .8f)).GetSafeNormal();
                    Strip(At + Way * Size * .35 + Axis * Long * .5, FVector(-Way.Y, Way.X, 0.) * Rng.FRandRange(.10f, .19f), Axis * Long * .5, Light);
                }
                continue;
            }
            if (I % 2) continue;        // every second drop is large enough for a ring
            // The band of a ring is a low slope, so that it does not vanish at a flat angle; its light gathers on two sides.
            const double Radius = Size * (Phase == 1 ? 1.7 : Phase == 2 ? 3.3 : 5.2), Band = .20 + .07 * Phase;
            for (int32 K = 0; K < RingSides; ++K)
            {
                const double A = Yaw + UE_DOUBLE_TWO_PI * K / RingSides, B = Yaw + UE_DOUBLE_TWO_PI * (K + 1) / RingSides;
                const FVector Wa(FMath::Cos(A), FMath::Sin(A), 0.), Wb(FMath::Cos(B), FMath::Sin(B), 0.);
                const auto Of = [&](double Angle) { return SpotAt(Light * (.18f + .82f * FMath::Square(float(FMath::Cos(Angle - Yaw * 1.7))))); };
                const float La = Of(A), Lb = Of(B);
                Put({At + Wa * (Radius - Band) + FVector(0., 0., .3), At + Wa * (Radius + Band) + FVector(0., 0., .08), At + Wb * (Radius + Band) + FVector(0., 0., .08), At + Wb * (Radius - Band) + FVector(0., 0., .3)},
                    {Spot(-1.f, La), Spot(1.f, La), Spot(1.f, Lb), Spot(-1.f, Lb)});
            }
        }
    });
}

// The parts of the finer rain, made once. Without the material that fades before the lens there are none, and the older pieces fall.
void UPalmRain::Spin()
{
    if (Softs.Num() != 2) return;
    const double Began = FPlatformTime::Seconds();
    const int32 Before = Quads;
    const auto Hang = [this](UStaticMesh* Mesh, UMaterialInterface* Parent, const FLinearColor& Tint, float Whole)
    {
        UStaticMeshComponent* const Piece = Place(Mesh, Tint);
        Pieces.Pop();
        Glows.Pop();
        UMaterialInstanceDynamic* const Look = UMaterialInstanceDynamic::Create(Parent, this);
        if (Whole > 0.f) { Look->SetScalarParameterValue(TEXT("Beam"), 0.f); Look->SetScalarParameterValue(TEXT("Near"), Whole); }
        Look->SetScalarParameterValue(TEXT("Glow"), 0.f);
        Look->SetVectorParameterValue(TEXT("Tint"), Tint);
        Piece->SetMaterial(0, Look);
        Fine.Add(Piece);
        FineLooks.Add(Look);
    };
    UMaterialInterface* const Soft = Softs[0]->Parent;
    for (int32 I = 0; I < Layers; ++I) Hang(Threads(I), Soft, ThreadWater, Spun[I].Whole);
    const int32 Woven = Quads - Before;
    for (int32 I = 0; I < UE_ARRAY_COUNT(HaloKinds); ++I) HaloShapes.Add(HaloMesh(I));
    for (int32 I = 0; I < MaxHalos; ++I) Hang(HaloShapes[0], Soft, FLinearColor::White, 260.f);
    for (int32 I = 0; I < Drips; ++I) Hang(DripMesh(I), GlowMaterial, ThreadWater * .82f, 0.f);
    Halos.SetNum(MaxHalos);
    for (int32 I = 0; I < Layers; ++I) Eyes[I] = FVector(I * 170., I * 90., I * 40.);
    UE_LOG(LogTemp, Display, TEXT("PALM_RAINFINE layers=%d threads=%d halos=%d drips=%d ms=%.0f"), Layers, Woven, MaxHalos, Drips, (FPlatformTime::Seconds() - Began) * 1000.);
}

// Everything falls along the axis of its frame. What the camera moves is taken off, so that the drops stay where they are; the frame turns round the camera, and a gust swings the
// near rain and the far a little apart.
void UPalmRain::MoveThreads(const FVector& Hangs, float Glow, float Lens, float DeltaTime)
{
    Blows += DeltaTime;
    if (Blows > 1.e5) Blows = 0.;
    const FVector Went = Hangs - HungAt;
    HungAt = Hangs;
    if (FMath::Abs(Lens - FineLens) > .04f)
    {
        FineLens = Lens;
        for (int32 I = 0; I < Layers; ++I) FineLooks[I]->SetScalarParameterValue(TEXT("Near"), Lens * Spun[I].Whole);
    }
    const float Lit = ShineNow.GetMax();
    if (!ShineNow.Equals(ShineShown, .04f))
    {
        ShineShown = ShineNow;
        for (int32 I = 0; I < 2; ++I) FineLooks[I]->SetVectorParameterValue(TEXT("Tint"), FMath::Lerp(ThreadWater, ShineNow * (ThreadWater.G / FMath::Max(Lit, .01f)), .6f * Lit));
    }
    for (int32 I = 0; I < Layers; ++I)
    {
        const FSpun& Of = Spun[I];
        const double Phase = 1.9 * I;
        const FQuat Tilt = FQuat::FindBetweenNormals(FVector::UpVector, FVector(-Lean * (1. + .5 * Gust(Blows, Phase)), .06 * Gust(.8 * Blows, Phase + 4.), 1.).GetSafeNormal());
        if (I == 1) Leans = Tilt;
        FVector& Eye = Eyes[I];
        Eye += Tilt.UnrotateVector(Went);
        Eye.Z += Of.Speed * DeltaTime;
        const double Up = FMath::FloorToDouble(Eye.Z / Of.High);
        Eye = FVector(Wrap(Eye.X - Up * AsideX * Of.Tile, Of.Tile), Wrap(Eye.Y - Up * AsideY * Of.Tile, Of.Tile), Eye.Z - Up * Of.High);
        // A gust brings more of it, too. Close to a lamp the rain has its colour.
        const float Shown = Glow * Of.Bright * float(1. + .22 * Gust(1.3 * Blows, Phase + 1.)) * (I == 2 ? (1.f - Inside) * FarShare : 1.f - Roofed) * (1.f + (I == 2 ? .3f : 1.1f) * Lit);
        UStaticMeshComponent* const Piece = Fine[I];
        Piece->SetVisibility(Shown > .0002f);
        if (Shown <= .0002f) continue;
        UMaterialInstanceDynamic* const Look = FineLooks[I];
        if (FMath::Abs(Shown - ThreadShown[I]) > .01f * Shown) { ThreadShown[I] = Shown; Look->SetScalarParameterValue(TEXT("Glow"), Shown); }
        Piece->SetWorldLocationAndRotation(Hangs - Tilt.RotateVector(Eye), Tilt);
    }
}

// Which lamps have rain round them: the nearest that are on and stand under the sky, no two close together. A few are asked a frame; a round takes about a quarter of a second.
void UPalmRain::TakeLamps(UWorld& World, const FVector& Camera, const FVector& Ahead, float Dark)
{
    const int32 Count = FPalmBeachLook::LampCount(&World), Most = FMath::Clamp(CVarRainLamps.GetValueOnGameThread(), 0, MaxHalos) / (bSpare ? 2 : 1);
    if (Dark < .2f || Most == 0 || Count == 0)
    {
        for (FHalo& Halo : Halos) Halo.bWanted = false;
        Shine = FLinearColor::Black;
        LampAt = 0;
        Found.Reset();
        return;
    }
    int32 Looks = 3;            // lamps a frame of which nobody knows yet whether it rains there; the others wait for the next round
    for (int32 K = 0; K < 48 && LampAt < Count; ++K, ++LampAt)
    {
        FPalmBeachLook::FLampSeen Lamp;
        if (!FPalmBeachLook::LampAt(&World, LampAt, Lamp) || !Lamp.Light->IsVisible() || Lamp.Light->Intensity <= .4f * Lamp.Own) continue;
        const FVector At = Lamp.Light->GetComponentLocation(), To = At - Camera;
        const double Away = To.Size();
        if (Away >= HaloKinds[2].Until) continue;
        const bool* Open = Skies.Find(Lamp.Light);
        if (!Open)
        {
            if (Looks-- <= 0) continue;
            // Straight up there is its own lantern: four looks beside it. Two that find nothing are enough, a lamp on a wall has the wall on the other side.
            int32 Free = 0;
            const FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmRainLamp), false);
            for (const FVector& Aside : {FVector(130., 0., 40.), FVector(-130., 0., 40.), FVector(0., 130., 40.), FVector(0., -130., 40.)})
                Free += World.LineTraceTestByChannel(At + Aside, At + Aside + FVector(0., 0., 3000.), ECC_Visibility, Query) ? 0 : 1;
            Open = &Skies.Add(Lamp.Light, Free >= 2);
        }
        if (*Open) Found.Add({(To | Ahead) < .35 * Away ? Away * 3. : Away, Lamp.Light});
    }
    if (LampAt < Count) return;
    LampAt = 0;
    Found.Sort([](const FFound& A, const FFound& B) { return A.Away < B.Away; });
    TArray<const ULocalLightComponent*, TInlineAllocator<MaxHalos>> Best;
    TArray<TWeakObjectPtr<ULocalLightComponent>, TInlineAllocator<MaxHalos>> Fresh;
    FLinearColor Sum = FLinearColor::Black;
    for (const FFound& Each : Found)
    {
        const ULocalLightComponent* const Light = Each.Lamp.Get();
        if (!Light) continue;
        if (Best.Num() >= Most) break;
        const FVector At = Light->GetComponentLocation();
        if (Best.ContainsByPredicate([&At](const ULocalLightComponent* Other) { return FVector::DistSquared(Other->GetComponentLocation(), At) < FMath::Square(260.); })) continue;
        Best.Add(Light);
        const FLinearColor Colour = FLinearColor(Light->LightColor) * (Light->bUseTemperature ? FLinearColor::MakeFromColorTemperature(Light->Temperature) : FLinearColor::White);
        const FLinearColor Pure = Colour / FMath::Max(Colour.GetMax(), .01f);
        Sum += Pure * float(1. / (1. + FMath::Square(FVector::Dist(At, Camera) / 330.)));
        FHalo* const Had = Halos.FindByPredicate([&Each](const FHalo& Halo) { return Halo.Lamp == Each.Lamp && Halo.Size != INDEX_NONE; });
        if (!Had) Fresh.Add(Each.Lamp);
        else if (const int32 Fits = HaloFor(FVector::Dist(At, Camera), Had->Size); Fits != Had->Size)
        {
            Had->Size = Fits;
            Fine[Halo0 + int32(Had - Halos.GetData())]->SetStaticMesh(HaloShapes[Fits]);
        }
    }
    Found.Reset();
    Shine = Sum * (1.f / FMath::Max(1.f, Sum.GetMax()));
    for (FHalo& Halo : Halos) Halo.bWanted = Halo.Lamp.IsValid() && Best.Contains(Halo.Lamp.Get());
    for (const TWeakObjectPtr<ULocalLightComponent>& Weak : Fresh)
    {
        FHalo* const Free = Halos.FindByPredicate([](const FHalo& Halo) { return !Halo.bWanted && Halo.Share <= 0.f; });
        const ULocalLightComponent* const Light = Weak.Get();
        if (!Free || !Light) break;
        *Free = FHalo();
        Free->Lamp = Weak;
        Free->bWanted = true;
        Free->At = Light->GetComponentLocation();
        Free->Reach = FMath::Clamp(Light->AttenuationRadius * .4f, 120.f, 300.f);
        const FLinearColor Colour = FLinearColor(Light->LightColor) * (Light->bUseTemperature ? FLinearColor::MakeFromColorTemperature(Light->Temperature) : FLinearColor::White);
        Free->Tint = Colour / FMath::Max(Colour.GetMax(), .01f);
        Free->Size = HaloFor(FVector::Dist(Free->At, Camera), INDEX_NONE);
        const int32 Slot = Halo0 + int32(Free - Halos.GetData());
        Fine[Slot]->SetStaticMesh(HaloShapes[Free->Size]);
        FineLooks[Slot]->SetVectorParameterValue(TEXT("Tint"), FMath::Lerp(FLinearColor::White, Free->Tint, .8f));
    }
}

void UPalmRain::MoveHalos(const FVector& Camera, const FVector& Ahead, bool bAlone, float Rain, float Dark, float DeltaTime)
{
    if (const bool bWant = CVarRainRest.GetValueOnGameThread() != 0; bWant != bRests)
    {
        UE_LOG(LogTemp, Display, TEXT("PALM_RAIN_REST was=%d frames=%u moved=%lld left=%lld"), bRests ? 1 : 0, HaloTicks, HalosMoved, HalosLeft);
        bRests = bWant;
        HaloTicks = 0;
        HalosMoved = HalosLeft = 0;
    }
    ++HaloTicks;
    const float Power = FMath::Max(CVarRainGlow.GetValueOnGameThread(), 0.f) * Rain * FMath::SmoothStep(.2f, .7f, Dark);
    for (int32 I = 0; I < Halos.Num(); ++I)
    {
        FHalo& Halo = Halos[I];
        UStaticMeshComponent* const Piece = Fine[Halo0 + I];
        Halo.Share = FMath::FInterpConstantTo(Halo.Share, Halo.bWanted && Halo.Lamp.IsValid() ? 1.f : 0.f, DeltaTime, 2.f);
        const float Glow = Halo.Size == INDEX_NONE ? 0.f : .62f * Power * Halo.Share;
        Piece->SetVisibility(Glow > .004f);
        if (Glow <= .004f) continue;
        if (FMath::Abs(Glow - Halo.Shown) > .02f) { Halo.Shown = Glow; FineLooks[Halo0 + I]->SetScalarParameterValue(TEXT("Glow"), Glow); }
        Halo.Gone += Spun[1].Speed * DeltaTime;
        if (Halo.Gone > HaloFall)
        {
            Halo.Gone = Wrap(Halo.Gone, HaloFall);
            Halo.Yaw = FMath::FRandRange(0.f, 360.f);
        }
        // Behind his back it falls unseen, and only every eighth frame sees to it. Not while there are two pictures: the other one may look that way.
        if (bRests && bAlone && Halo.bPlaced && ((HaloTicks + I) & 7u) != 0u && ((Halo.At - Camera) | Ahead) < -(Halo.Reach + HaloFall + HaloUnder + 100.)) { ++HalosLeft; continue; }
        Halo.bPlaced = true;
        ++HalosMoved;
        const double Size = Halo.Reach / HaloReach;
        Piece->SetWorldTransform(FTransform(Leans * FQuat(FRotator(0., Halo.Yaw, 0.)), Halo.At + Leans.RotateVector(FVector(0., 0., .5 * HaloFall - Halo.Gone)) - FVector(0., 0., HaloUnder), FVector(Size)));
    }
}

// Flat ground under the sky before the camera, at the first of these distances that has any; what the older drops ask, see MoveSplashes.
bool UPalmRain::Ground(UWorld& World, const FVector& Camera, const FVector& Way, TConstArrayView<double> Offs, const AActor* His, FVector& Out) const
{
    const FCollisionObjectQueryParams Fixed(ECC_WorldStatic);
    const FCollisionQueryParams All(SCENE_QUERY_STAT(PalmRainDrip), false, His);
    const double Knee = PalmBeachTraffic::Active() ? PalmBeachTraffic::RoadZ() + 50. : 1.e9, Van = Knee + 210.;
    for (const double Off : Offs)
    {
        const FVector From = Camera + Way * Off;
        FCollisionQueryParams Query = All;
        FHitResult Hit;
        for (int32 Try = 0; Try < 4 && World.LineTraceSingleByObjectType(Hit, From, From - FVector(0., 0., 1200.), Fixed, Query); ++Try)
        {
            if (Hit.ImpactPoint.Z > Knee && Hit.ImpactPoint.Z < Van) { Query.AddIgnoredComponent(Hit.GetComponent()); continue; }
            if (Hit.bStartPenetrating || Hit.ImpactNormal.Z <= .95 || World.LineTraceTestByObjectType(Hit.ImpactPoint + FVector(0., 0., 260.), Hit.ImpactPoint + FVector(0., 0., 3000.), Fixed, All)) break;
            Out = Hit.ImpactPoint;
            return true;
        }
    }
    return false;
}

// A step of the clock: the four looks of a drop hand their places on, the last is forgotten, and new drops hit the ground.
void UPalmRain::MoveDrips(UWorld& World, const FVector& Camera, const FVector& Ahead, const AActor* His, float Glow, float DeltaTime)
{
    NextGround -= DeltaTime;
    if (NextGround <= 0.f)
    {
        NextGround = .25f;
        const FVector Way = FVector(Ahead.X, Ahead.Y, 0.).GetSafeNormal();
        bDripGround[0] = Ground(World, Camera, Way, {NearDisc, 200., 0.}, His, DripAt[0]);
        bDripGround[1] = Ground(World, Camera, Way, {FarDisc, 800.}, His, DripAt[1]);
        bSplashGround = bDripGround[0];         // the puddles ask how high the ground is
        if (bSplashGround) SplashAt = DripAt[0];
    }
    NextDrip -= DeltaTime;
    const bool bStep = NextDrip <= 0.f;
    if (bStep)
    {
        NextDrip = DripTime;
        for (int32 I = Phases - 1; I > 0; --I) Falls[I] = Falls[I - 1];
        Falls[0] = FTransform(FRotator(0., FMath::FRandRange(0.f, 360.f), 0.), DripAt[0] + FVector(FMath::FRandRange(-40.f, 40.f), FMath::FRandRange(-40.f, 40.f), .15));
    }
    for (int32 I = 0; I < 2; ++I) DripShare[I] = FMath::FInterpConstantTo(DripShare[I], bDripGround[I] ? 1.f : 0.f, DeltaTime, 4.f);
    for (int32 I = 0; I < Drips; ++I)
    {
        const bool bFar = I == Phases;
        const float Shown = Glow * PhaseLight[I] * DripShare[bFar ? 1 : 0] * (1.f + .9f * ShineNow.GetMax());
        UStaticMeshComponent* const Piece = Fine[Drip0 + I];
        Piece->SetVisibility(Shown > .0005f);
        if (Shown <= .0005f || !bStep) continue;
        FineLooks[Drip0 + I]->SetScalarParameterValue(TEXT("Glow"), Shown);
        if (bFar) Piece->SetWorldLocationAndRotation(DripAt[1] + FVector(FMath::FRandRange(-90.f, 90.f), FMath::FRandRange(-90.f, 90.f), .1), FRotator(0., FMath::FRandRange(0.f, 360.f), 0.));
        else Piece->SetWorldTransform(Falls[I]);
    }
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
    Grain = INDEX_NONE;         // the older pieces are made when they are asked for
    for (int32 I = 0; I < 3; ++I) Place(nullptr, Water);
    if (UMaterialInterface* const Soft = Cast<UMaterialInterface>(StaticLoadObject(UMaterialInterface::StaticClass(), nullptr, TEXT("/Game/PalmDetail/M_PalmBeam.M_PalmBeam"), nullptr, LOAD_NoWarn | LOAD_Quiet)))
        for (int32 I = 0; I < 2; ++I)
        {
            UMaterialInstanceDynamic* const Copy = UMaterialInstanceDynamic::Create(Soft, this);
            Copy->SetScalarParameterValue(TEXT("Beam"), 0.f);
            Copy->SetScalarParameterValue(TEXT("Near"), StreaksOf(WantedGrain(), I).Whole);
            Copy->SetScalarParameterValue(TEXT("Glow"), 0.f);
            Copy->SetVectorParameterValue(TEXT("Tint"), Water * 1.2f);      // it has no heart of its own
            Softs.Add(Copy);
        }
    Spin();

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
    for (UStaticMeshComponent* Piece : Fine) if (Piece) Piece->SetVisibility(false);
    for (FHalo& Halo : Halos) Halo = FHalo();
    DripShare[0] = DripShare[1] = 0.f;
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

    const float Light = Dark < .6f ? FMath::Lerp(.36f, .27f, Dark / .6f) : FMath::Lerp(.27f, .22f, (Dark - .6f) / .4f);
    const float Glow = FMath::Max(CVarRainGlow.GetValueOnGameThread(), 0.f) * Light / 6.f * Rain;
    Fallen += FallSpeed * DeltaTime;
    if (Fallen > 1.e7) Fallen = 0.;
    FarShare = FMath::FInterpConstantTo(FarShare, bSpare ? 0.f : 1.f, DeltaTime, .5f);
    // The thick streaks of a downpour reach nine metres each way, and a film camera beside his picture drives twelve ahead of him and looks back. Hung round the middle between the two, the same rain falls before either lens.
    PalmViews::FPicture Seen[2];
    const int32 PicturesNow = PalmViews::Of(World, Seen);
    const bool bBoth = PicturesNow > 1 && FVector::DistSquared(Seen[0].At, Seen[1].At) < FMath::Square(1300.);
    const FVector Hangs = bBoth ? (Seen[0].At + Seen[1].At) * .5 : Camera;
    const bool bFineNow = Fine.Num() > 0 && CVarRainThreads.GetValueOnGameThread() != 0, bDripsNow = Fine.Num() > 0 && CVarRainSplash.GetValueOnGameThread() != 0;
    if (bFineNow != bFine || bDripsNow != bDrips)
    {
        bFine = bFineNow;
        bDrips = bDripsNow;
        for (int32 I = 0; I < 3; ++I) if (I < 2 ? bFine : bDrips) Pieces[I]->SetVisibility(false);
        for (int32 I = 0; I < Fine.Num(); ++I) if (I < Drip0 ? !bFine : !bDrips) Fine[I]->SetVisibility(false);
        UE_LOG(LogTemp, Display, TEXT("PALM_RAINFINE fine=%d splash=%d lamps=%d"), bFine ? 1 : 0, bDrips ? 1 : 0, CVarRainLamps.GetValueOnGameThread());
    }
    if (bFine)
    {
        // Without a lamp behind it rain is all but dark; the lamps bring theirs.
        TakeLamps(World, Camera, Ahead, Rain > 0.f ? Dark : 0.f);
        ShineNow += (Shine - ShineNow) * FMath::Min(1.f, 2.5f * DeltaTime);
        const float Wider = FMath::Clamp(.4663f / FMath::Tan(FMath::DegreesToRadians(.5f * FMath::Clamp(PC->PlayerCameraManager->GetFOVAngle(), 5.f, 140.f))), .6f, 2.2f);
        MoveThreads(Hangs, Glow * FMath::Lerp(1.f, .6f, FMath::SmoothStep(.3f, .8f, Dark)), Wider, DeltaTime);
        MoveHalos(Camera, Ahead, PicturesNow < 2, Rain, Dark, DeltaTime);
    }
    else ShineNow = FLinearColor::Black;
    if (bDrips) MoveDrips(World, Camera, Ahead, His, Glow * 1.6f * FMath::Lerp(1.f, .7f, FMath::SmoothStep(.3f, .8f, Dark)) * (1.f - Inside), DeltaTime);
    if (bFine && bDrips)
    {
        MovePuddles(World, Camera, Wet, DeltaTime);
        MoveRings(World, Camera, Rain, DeltaTime);
        return;
    }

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
    for (int32 I = 0; I < 2 && !bFine; ++I)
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
    if (!bDrips) MoveSplashes(World, Camera, Ahead, His, Glow * (Grain > 0 ? 1.6f : .8f) * (1.f - Inside), DeltaTime);
    MovePuddles(World, Camera, Wet, DeltaTime);
    MoveRings(World, Camera, Rain, DeltaTime);
}

FString UPalmRain::Status() const
{
    int32 Lying = 0;
    for (const FPuddle& Puddle : Puddles) Lying += Puddle.Cell.X != MAX_int32 ? 1 : 0;
    const UPalmStreetWater* const Water = GetWorld() ? GetWorld()->GetSubsystem<UPalmStreetWater>() : nullptr;
    const UPalmRoadSpray* const Spray = GetWorld() ? GetWorld()->GetSubsystem<UPalmRoadSpray>() : nullptr;
    int32 Lit = 0;
    for (const FHalo& Halo : Halos) Lit += Halo.Share > 0.f ? 1 : 0;
    return FString::Printf(TEXT("shown=%d fine=%d drips=%d halos=%d far=%.2f roof=%d inside=%.2f splashes=%.2f puddles=%d rings=%d ringed=%d %s %s"), bShown ? 1 : 0, bFine ? 1 : 0, bDrips ? 1 : 0, Lit, FarShare, bRoof ? 1 : 0, Inside, bDrips ? DripShare[0] : SplashShare, Lying, Rings.Num(), Ringed.Num(),
        Water ? *Water->Status() : TEXT("streets=0"), Spray ? *Spray->Status() : TEXT("mists=0"));
}
