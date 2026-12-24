#include "PalmSkyGlow.h"
#include "PalmCityState.h"
#include "PalmMapBeachLook.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"

namespace
{
TAutoConsoleVariable<float> CVarSkyGlow(TEXT("palm.Weather.SkyGlow"), 1.f,
    TEXT("How strong the colours painted over the picture of the sky are: the horizon round the sun, the belt, the halo and the sun's disc. 0 = the picture alone."), ECVF_Default);
TAutoConsoleVariable<int32> CVarThunder(TEXT("palm.Weather.Thunder"), 1, TEXT("1 = lightning every 9 to 22 seconds when it rains after sunset; 0 = none."), ECVF_Default);

constexpr double Unit = 1000., Far = 700.;      // the shells are made ten metres wide and shown seven kilometres wide
constexpr double MoonUp = 24.;
constexpr int32 BoltCount = 5;

// The material's light falls off from the middle of its picture, light = share ^ 2.2 with share = 1 at the middle and 0 at the rim. So the place in the
// picture says how bright a corner of the mesh is, and any slope of light can be laid over any shape.
float InPicture(float Light) { return .5f + .5f * (1.f - FMath::Pow(FMath::Clamp(Light, 0.f, 1.f), 1.f / 2.2f)); }

struct FSheets
{
    FMeshDescription Description;
    FStaticMeshAttributes At;
    FPolygonGroupID Group;

    FSheets() : At(Description)
    {
        At.Register();
        At.GetVertexInstanceUVs().SetNumChannels(1);
        Group = Description.CreatePolygonGroup();
        At.GetPolygonGroupMaterialSlotNames()[Group] = TEXT("Glow");
    }

    // Across by Along squares; Each(I, K, Place, U) says where a corner is and what it takes of the picture.
    void Add(int32 Across, int32 Along, TFunctionRef<void(int32, int32, FVector&, float&)> Each)
    {
        auto Places = At.GetVertexPositions();
        auto Normals = At.GetVertexInstanceNormals();
        auto Tangents = At.GetVertexInstanceTangents();
        auto Signs = At.GetVertexInstanceBinormalSigns();
        auto Colours = At.GetVertexInstanceColors();
        auto Uvs = At.GetVertexInstanceUVs();
        struct FCorner { FVector Place = FVector::ZeroVector; float U = 1.f; };
        TArray<FCorner> Wanted;
        Wanted.SetNum((Across + 1) * (Along + 1));
        for (int32 K = 0; K <= Along; ++K)
            for (int32 I = 0; I <= Across; ++I)
            {
                FCorner& Corner = Wanted[K * (Across + 1) + I];
                Each(I, K, Corner.Place, Corner.U);
            }
        // Squares without any light are left out: they would cost as much as the others.
        const auto Dark = [&](int32 A) { const int32 B = A + Across + 1; return FMath::Min(FMath::Min(Wanted[A].U, Wanted[A + 1].U), FMath::Min(Wanted[B].U, Wanted[B + 1].U)) > .985f; };
        TArray<bool> Used;
        Used.Init(false, Wanted.Num());
        for (int32 K = 0; K < Along; ++K)
            for (int32 I = 0; I < Across; ++I)
                if (const int32 A = K * (Across + 1) + I, B = A + Across + 1; !Dark(A)) Used[A] = Used[A + 1] = Used[B] = Used[B + 1] = true;
        TArray<FVertexInstanceID> Corners;
        Corners.Init(FVertexInstanceID(INDEX_NONE), Wanted.Num());
        for (int32 K = 0; K <= Along; ++K)
            for (int32 I = 0; I <= Across; ++I)
            {
                const int32 This = K * (Across + 1) + I;
                if (!Used[This]) continue;
                const FVector& Place = Wanted[This].Place;
                const float U = Wanted[This].U;
                const FVertexID Vertex = Description.CreateVertex();
                Places[Vertex] = FVector3f(Place);
                const FVertexInstanceID Corner = Description.CreateVertexInstance(Vertex);
                Normals[Corner] = FVector3f(-1.f, 0.f, 0.f);        // nothing lights it, but a mesh has to have them
                Tangents[Corner] = FVector3f(0.f, 1.f, 0.f);
                Signs[Corner] = 1.f;
                Colours[Corner] = FVector4f(1.f, 1.f, 1.f, 1.f);
                Uvs.Set(Corner, 0, FVector2f(U, .5f));
                Corners[This] = Corner;
            }
        for (int32 K = 0; K < Along; ++K)
            for (int32 I = 0; I < Across; ++I)
            {
                const int32 A = K * (Across + 1) + I, B = A + Across + 1;
                if (Dark(A)) continue;
                const FVertexInstanceID One[3] = {Corners[A], Corners[A + 1], Corners[B + 1]}, Two[3] = {Corners[A], Corners[B + 1], Corners[B]};
                Description.CreateTriangle(Group, TArrayView<const FVertexInstanceID>(One, 3));
                Description.CreateTriangle(Group, TArrayView<const FVertexInstanceID>(Two, 3));
            }
    }

    UStaticMesh* Finish(UObject* Outer, UMaterialInterface* Material)
    {
        UStaticMesh* Mesh = NewObject<UStaticMesh>(Outer, NAME_None, RF_Transient);
        Mesh->GetStaticMaterials().Add_GetRef(FStaticMaterial(Material, TEXT("Glow"))).UVChannelData = FMeshUVChannelInfo(100.f);      // the packaged game does not measure it
        UStaticMesh::FBuildMeshDescriptionsParams Build;
        Build.bMarkPackageDirty = false;
        Build.bCommitMeshDescription = false;
        Build.bFastBuild = true;
        Build.bBuildSimpleCollision = false;
        UStaticMesh::FBuildMeshDescriptionsLODParams Level;
        Level.bUseFullPrecisionUVs = true;
        Build.PerLODOverrides.Add(Level);
        Mesh->BuildFromMeshDescriptions({&Description}, Build);
        return Mesh;
    }
};

FVector Toward(double Yaw, double Up) { return FRotator(Up, Yaw, 0.).Vector() * Unit; }

// A shell round the camera between two heights, with closer steps at its lower rim. Light(yaw from the sun, height), in degrees.
UStaticMesh* Shell(UObject* Outer, UMaterialInterface* Material, float From, float To, TFunctionRef<float(float, float)> Light)
{
    constexpr int32 Round = 72, High = 22;
    FSheets Sheets;
    Sheets.Add(Round, High, [&](int32 I, int32 K, FVector& Place, float& U)
    {
        const float Yaw = 360.f * I / Round - 180.f, Up = From + (To - From) * FMath::Pow(float(K) / High, 1.6f);
        Place = Toward(Yaw, Up);
        U = InPicture(Light(Yaw, Up));
    });
    return Sheets.Finish(Outer, Material);
}

// A round plate of so many degrees round +X.
UStaticMesh* Plate(UObject* Outer, UMaterialInterface* Material, float Wide, TFunctionRef<float(float, float)> Light)
{
    constexpr int32 Round = 48, Rings = 14;
    FSheets Sheets;
    Sheets.Add(Round, Rings, [&](int32 I, int32 K, FVector& Place, float& U)
    {
        const float Share = float(K) / Rings, Angle = UE_TWO_PI * I / Round;
        const double Out = FMath::Tan(FMath::DegreesToRadians(double(Wide * Share)));
        Place = FVector(1., Out * FMath::Cos(Angle), Out * FMath::Sin(Angle)).GetSafeNormal() * Unit;
        U = InPicture(Light(Share, Angle));
    });
    return Sheets.Finish(Outer, Material);
}

// Six hundred stars over the whole sky, few of them bright, and none low where the haze of the city is.
UStaticMesh* Stars(UObject* Outer, UMaterialInterface* Material)
{
    FSheets Sheets;
    FRandomStream Rng(61);
    for (int32 Star = 0; Star < 600; ++Star)
    {
        const float Up = FMath::RadiansToDegrees(FMath::Asin(Rng.FRandRange(.1f, 1.f))), Yaw = Rng.FRandRange(-180.f, 180.f), Rare = FMath::Pow(Rng.FRand(), 3.f);
        const float Light = (.18f + .82f * Rare) * FMath::SmoothStep(5.f, 24.f, Up);
        const FVector Middle = Toward(Yaw, Up), Side = FVector::CrossProduct(FVector::UpVector, Middle).GetSafeNormal(), Top = FVector::CrossProduct(Middle, Side).GetSafeNormal();
        const double Half = Unit * (.0013 + .0011 * Rare);
        Sheets.Add(2, 2, [&](int32 I, int32 K, FVector& Place, float& U)
        {
            Place = Middle + (Side * (I - 1) + Top * (K - 1)) * (Half * (I != 1 && K != 1 ? .7 : 1.));
            U = I == 1 && K == 1 ? InPicture(Light) : 1.f;
        });
    }
    return Sheets.Finish(Outer, Material);
}

// Long thin clouds between three and forty degrees, brighter towards the sun: noise on a cylinder, so that it closes behind one's back, stretched sideways,
// its rows bent by a slower noise.
UStaticMesh* Clouds(UObject* Outer, UMaterialInterface* Material)
{
    constexpr int32 Round = 400, High = 80;
    FSheets Sheets;
    Sheets.Add(Round, High, [&](int32 I, int32 K, FVector& Place, float& U)
    {
        const float Yaw = 360.f * I / Round - 180.f, Up = 3.f + 39.f * K / High, Angle = FMath::DegreesToRadians(Yaw);
        const float X = 2.6f * FMath::Cos(Angle), Y = 2.6f * FMath::Sin(Angle);
        const float Row = (Up + 5.f * FMath::PerlinNoise3D(FVector(X * .6f + 11.f, Y * .6f, Up * .05f))) * .3f / (1.f + .02f * Up);
        float Sum = .22f * FMath::PerlinNoise3D(FVector(X * .5f, Y * .5f + 7.f, 1.5f + .03f * Up)), Part = 1.f, Fine = 1.f;
        for (int32 Step = 0; Step < 4; ++Step, Part *= .55f, Fine *= 2.03f) Sum += Part * FMath::PerlinNoise3D(FVector(X * Fine + 31.f * Step, Y * Fine, Row * Fine));
        const float Near = FMath::Pow(.5f + .5f * FMath::Cos(Angle), 1.6f);
        Place = Toward(Yaw, Up);
        U = InPicture(FMath::SmoothStep(-.02f, .62f, Sum) * FMath::SmoothStep(3.f, 9.f, Up) * (1.f - FMath::SmoothStep(24.f, 42.f, Up)) * (.35f + .65f * Near));
    });
    return Sheets.Finish(Outer, Material);
}

// One bolt, a crooked ribbon from the clouds to the ground with a wide faint one over it, and three that branch off. In its own metres, seen along X.
UStaticMesh* Bolt(UObject* Outer, UMaterialInterface* Material, FRandomStream& Rng)
{
    FSheets Sheets;
    const auto Way = [&Rng](FVector2D From, FVector2D To, int32 Halvings, double Crooked)
    {
        TArray<FVector2D> Line = {From, To};
        for (int32 Step = 0; Step < Halvings; ++Step, Crooked *= .55)
        {
            TArray<FVector2D> Finer;
            for (int32 I = 0; I + 1 < Line.Num(); ++I)
            {
                Finer.Add(Line[I]);
                Finer.Add((Line[I] + Line[I + 1]) * .5 + FVector2D(Rng.FRandRange(-1.f, 1.f), Rng.FRandRange(-.35f, .35f)) * Crooked);
            }
            Finer.Add(Line.Last());
            Line = MoveTemp(Finer);
        }
        return Line;
    };
    const auto Ribbon = [&Sheets](const TArray<FVector2D>& Line, double Half, float Light, double Thin)
    {
        Sheets.Add(2, Line.Num() - 1, [&](int32 I, int32 K, FVector& Place, float& U)
        {
            const FVector2D Along = (Line[FMath::Min(K + 1, Line.Num() - 1)] - Line[FMath::Max(K - 1, 0)]).GetSafeNormal();
            const double Wide = Half * FMath::Lerp(1., Thin, double(K) / (Line.Num() - 1));
            const FVector2D P = Line[K] + FVector2D(-Along.Y, Along.X) * (Wide * (I - 1));
            Place = FVector(0., P.X, P.Y);
            U = I == 1 ? InPicture(Light) : 1.f;
        });
    };
    const TArray<FVector2D> Main = Way(FVector2D(Rng.FRandRange(-25000.f, 25000.f), 120000.), FVector2D(0., -3000.), 6, 15000.);
    Ribbon(Main, 520., 1.f, .6);
    Ribbon(Main, 4200., .16f, .6);
    for (int32 I = 0; I < 3; ++I)
    {
        const FVector2D From = Main[Rng.RandRange(Main.Num() / 6, Main.Num() * 2 / 3)];
        const FVector2D To = From + FVector2D((Rng.FRand() < .5f ? -1. : 1.) * Rng.FRandRange(14000.f, 34000.f), -Rng.FRandRange(16000.f, 36000.f));
        const TArray<FVector2D> Branch = Way(From, To, 4, 5000.);
        Ribbon(Branch, 280., .75f, .15);
        Ribbon(Branch, 2200., .08f, .15);
    }
    return Sheets.Finish(Outer, Material);
}

// Up, a gap, up again and out: what the eye takes for lightning.
float FlashAt(float Age)
{
    if (Age < 0.f || Age > .75f) return 0.f;
    if (Age < .06f) return 1.f;
    if (Age < .11f) return .15f;
    if (Age < .22f) return .85f;
    return .85f * FMath::Square(1.f - (Age - .22f) / .53f);
}
}

bool UPalmSkyGlow::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
    return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UPalmSkyGlow::Deinitialize()
{
    bPrepared = bShown = false;
    Super::Deinitialize();
}

UStaticMeshComponent* UPalmSkyGlow::Place(UStaticMesh* Mesh, int32 Priority)
{
    AActor* const Owner = Priority < 0 ? Holder.Get() : BoltHolder.Get();
    UMaterialInstanceDynamic* Glow = UMaterialInstanceDynamic::Create(GlowMaterial, this);
    Glow->SetScalarParameterValue(TEXT("Glow"), 0.f);
    Glows.Add(Glow);
    UStaticMeshComponent* Piece = NewObject<UStaticMeshComponent>(Owner, NAME_None, RF_Transient);
    Piece->SetMobility(EComponentMobility::Movable);
    Piece->SetStaticMesh(Mesh);
    Piece->SetMaterial(0, Glow);
    Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Piece->SetGenerateOverlapEvents(false);
    Piece->SetCanEverAffectNavigation(false);
    Piece->SetCastShadow(false);
    Piece->bAffectDistanceFieldLighting = false;
    Piece->bAffectDynamicIndirectLighting = false;
    Piece->bAllowCullDistanceVolume = false;
    Piece->SetVisibleInRayTracing(false);
    Piece->TranslucencySortPriority = Priority;
    Piece->SetVisibility(false);
    Piece->SetupAttachment(Owner->GetRootComponent());
    Piece->RegisterComponent();
    return Piece;
}

void UPalmSkyGlow::Prepare(UWorld& World)
{
    if (bPrepared) return;
    bPrepared = true;
    const double From = FPlatformTime::Seconds();
    GlowMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/BlastFx/Materials/M_PalmGlow.M_PalmGlow"));
    if (!GlowMaterial)
    {
        UE_LOG(LogTemp, Warning, TEXT("PALM_SKYGLOW no material: the sky stays the picture it is"));
        return;
    }
    const auto Stand = [&World]() -> AActor*
    {
        FActorSpawnParameters Params;
        Params.ObjectFlags |= RF_Transient;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        AActor* Made = World.SpawnActor<AActor>(Params);
        if (!Made) return nullptr;
        USceneComponent* Root = NewObject<USceneComponent>(Made, NAME_None, RF_Transient);
        Root->SetMobility(EComponentMobility::Movable);
        Made->SetRootComponent(Root);
        Root->RegisterComponent();
        return Made;
    };
    Holder = Stand();
    BoltHolder = Stand();
    if (!Holder || !BoltHolder) return;

    // Light the horizon from a little under it, where the map may end, and leave the upper sky alone.
    const auto Rim = [](float Up) { return FMath::SmoothStep(-4.f, -1.f, Up) * (1.f - FMath::SmoothStep(26.f, 40.f, Up)); };
    // Round the sun: high where it stands, low and faint opposite.
    Meshes.Add(Shell(this, GlowMaterial, -4.f, 40.f, [&Rim](float Yaw, float Up)
    {
        const float Near = FMath::Pow(.5f + .5f * FMath::Cos(FMath::DegreesToRadians(Yaw)), 1.6f);
        return Near * FMath::Exp(-FMath::Max(Up, 0.f) / (5.f + 7.f * Near)) * Rim(Up);
    }));
    Meshes.Add(Shell(this, GlowMaterial, -4.f, 40.f, [&Rim](float, float Up)
    {
        return Rim(Up) * (Up < 5.f ? FMath::Lerp(.7f, 1.f, FMath::SmoothStep(0.f, 5.f, Up)) : FMath::Exp(-FMath::Square((Up - 5.f) / 12.f)));
    }));
    Meshes.Add(Plate(this, GlowMaterial, 20.f, [](float Share, float)
    {
        const float Out = Share * 20.f;
        return (.55f * FMath::Exp(-FMath::Square(Out / 4.5f)) + .45f * FMath::Exp(-Out / 6.f)) * (1.f - FMath::SmoothStep(.6f, 1.f, Share));
    }));
    Meshes.Add(Plate(this, GlowMaterial, 1.4f, [](float Share, float) { return 1.f - FMath::SmoothStep(.82f, 1.f, Share); }));
    Meshes.Add(Shell(this, GlowMaterial, 0.f, 90.f, [](float, float Up) { return FMath::SmoothStep(0.f, 38.f, Up); }));
    Meshes.Add(Stars(this, GlowMaterial));
    Meshes.Add(Plate(this, GlowMaterial, 1.35f, [](float Share, float Angle)
    {
        const float X = Share * FMath::Cos(Angle), Y = Share * FMath::Sin(Angle);
        const auto Sea = [X, Y](float Sx, float Sy, float Wide) { return FMath::Exp(-(FMath::Square(X - Sx) + FMath::Square(Y - Sy)) / (Wide * Wide)); };
        return (1.f - .45f * FMath::Min(1.f, Sea(-.3f, .35f, .3f) + Sea(.2f, .45f, .22f) + Sea(-.45f, -.1f, .28f) + .7f * Sea(.4f, .05f, .2f))) * (1.f - FMath::SmoothStep(.86f, 1.f, Share));
    }));
    UStaticMesh* const RoundTheSun = Meshes[2];        // an array must not be given a piece of itself
    Meshes.Add(RoundTheSun);
    Meshes.Add(Clouds(this, GlowMaterial));
    // The last degrees over the roofs: what makes a sky go from gold to blue instead of being one colour. The haze takes most of it, so its colours are large.
    Meshes.Add(Shell(this, GlowMaterial, -4.f, 15.f, [](float Yaw, float Up)
    {
        const float Near = FMath::Pow(.5f + .5f * FMath::Cos(FMath::DegreesToRadians(Yaw)), 1.6f);
        return FMath::Exp(-FMath::Square(FMath::Max(Up, 0.f) / 5.5f)) * (.45f + .55f * Near) * FMath::SmoothStep(-4.f, -1.f, Up);
    }));
    // The veil: with the upper sky's it is as bright all over as a picture of the sky is without its clouds. Seen for some seconds only, while the dome changes its picture.
    Meshes.Add(Shell(this, GlowMaterial, -4.f, 90.f, [](float, float Up) { return FMath::Exp(-FMath::Max(Up, 0.f) / 30.f) * FMath::SmoothStep(-4.f, -1.f, Up); }));
    for (int32 I = 0; I < ShellCount; ++I)
    {
        Shells.Add(Place(Meshes[I], -5));
        Shells[I]->SetRelativeScale3D(FVector(Far));
    }
    FRandomStream Rng(1986);
    for (int32 I = 0; I < BoltCount; ++I)
    {
        Meshes.Add(Bolt(this, GlowMaterial, Rng));
        Bolts.Add(Place(Meshes.Last(), 1));
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_SKYGLOW start shells=%d bolts=%d ms=%.1f"), Shells.Num(), Bolts.Num(), (FPlatformTime::Seconds() - From) * 1000.);
}

void UPalmSkyGlow::Paint(int32 Which, const FLinearColor& Colour)
{
    const float Most = FMath::Max3(Colour.R, Colour.G, Colour.B);
    const FLinearColor& Was = Shown[Which];
    const float Off = FMath::Max3(FMath::Abs(Colour.R - Was.R), FMath::Abs(Colour.G - Was.G), FMath::Abs(Colour.B - Was.B));
    const bool bSeen = Most > .002f;
    if (Shells[Which]->GetVisibleFlag() != bSeen) Shells[Which]->SetVisibility(bSeen);
    if (!bSeen) { Shown[Which] = FLinearColor(0.f, 0.f, 0.f, 0.f); return; }     // so that the status does not name a sun that is gone
    if (Off <= .004f * Most) return;
    Shown[Which] = Colour;
    // The material adds a white heart of its own by Glow alone. Little glow and much tint leave the colour what it is.
    const float Little = .04f * Most;
    Glows[Which]->SetScalarParameterValue(TEXT("Glow"), Little);
    Glows[Which]->SetVectorParameterValue(TEXT("Tint"), FLinearColor(Colour.R / Little, Colour.G / Little, Colour.B / Little, 1.f));
}

void UPalmSkyGlow::Step(UWorld& World)
{
    if (Shells.Num() < ShellCount) return;
    FPalmSkyPaint Want;
    const float Strong = FMath::Clamp(CVarSkyGlow.GetValueOnGameThread(), 0.f, 10.f);
    const APlayerController* const PC = World.GetFirstPlayerController();
    if (Strong <= 0.f || !PC || !PC->PlayerCameraManager || !FPalmBeachLook::SkyPaint(&World, Want) || !Want.Any()) { HideShells(); return; }
    if (!bShown)
    {
        bShown = true;
        // All that lets light through is drawn in one row: the map's sky first, then these, then the smoke, the glass and the rain.
        Dome = FPalmBeachLook::SkyDome(&World);
        if (UStaticMeshComponent* Sky = Dome.Get())
        {
            DomeWas = Sky->TranslucencySortPriority;
            Sky->SetTranslucentSortPriority(-10);
        }
        UE_LOG(LogTemp, Display, TEXT("PALM_SKYGLOW on dome=%s"), *GetNameSafe(Dome.Get()));
    }
    const FVector Camera = PC->PlayerCameraManager->GetCameraLocation();
    if (FVector::DistSquared(Holder->GetActorLocation(), Camera) > FMath::Square(100.)) Holder->SetActorLocation(Camera);
    if (FMath::Abs(Want.SunYaw - YawShown) > .02f || FMath::Abs(Want.SunUp - UpShown) > .02f)
    {
        YawShown = Want.SunYaw;
        UpShown = Want.SunUp;
        Shells[0]->SetRelativeRotation(FRotator(0., Want.SunYaw, 0.));
        Shells[9]->SetRelativeRotation(FRotator(0., Want.SunYaw, 0.));
        Shells[2]->SetRelativeRotation(FRotator(Want.SunUp, Want.SunYaw, 0.));
        Shells[3]->SetRelativeRotation(FRotator(Want.SunUp, Want.SunYaw, 0.));
    }
    // On the side the night's light comes from. The moon hangs lower than that light does, to be in the picture.
    if (FMath::Abs(Want.MoonYaw - MoonShown) > .02f)
    {
        MoonShown = Want.MoonYaw;
        Shells[6]->SetRelativeRotation(FRotator(MoonUp, Want.MoonYaw, 0.));
        Shells[7]->SetRelativeRotation(FRotator(MoonUp, Want.MoonYaw, 0.));
    }
    // The clouds drift, eight degrees this way and that in an hour.
    if (const float Drift = Want.SunYaw + 8.f * float(FMath::Sin(World.GetTimeSeconds() * .002)); FMath::Abs(Drift - DriftShown) > .01f)
    {
        DriftShown = Drift;
        Shells[8]->SetRelativeRotation(FRotator(0., Drift, 0.));
    }
    Paint(0, Want.Sun * Strong);
    Paint(1, Want.Belt * Strong);
    Paint(2, Want.Halo * Strong);
    Paint(3, Want.Disc * Strong);
    Paint(4, Want.High * Strong);
    Paint(5, Want.Stars * Strong);
    Paint(6, Want.Moon * Strong);
    Paint(7, Want.Moon * (.05f * Strong));
    Paint(8, Want.Clouds * Strong);
    Paint(9, Want.Low * Strong);
    Paint(10, Want.Veil * Strong);
}

bool UPalmSkyGlow::Paints(const UWorld* World)
{
    const UPalmSkyGlow* const Self = World ? World->GetSubsystem<UPalmSkyGlow>() : nullptr;
    return Self && Self->Shells.Num() >= ShellCount && FMath::IsNearlyEqual(CVarSkyGlow.GetValueOnGameThread(), 1.f, .25f);
}

float UPalmSkyGlow::Storm(UWorld& World, float Rain, float Dark, float DeltaTime)
{
    if (CVarThunder.GetValueOnGameThread() != 0 && Rain > .5f && Dark > .25f && (NextStrike -= DeltaTime) <= 0.f)
    {
        NextStrike = FMath::FRandRange(9.f, 22.f);
        Strike(World);
    }
    if (FlashAge < 0.f) return Flash = 0.f;
    FlashAge += DeltaTime;
    Flash = FlashAt(FlashAge);
    if (Bolts.IsValidIndex(BoltOn))
    {
        const bool bSeen = FlashAge < .3f;
        Glows[Shells.Num() + BoltOn]->SetScalarParameterValue(TEXT("Glow"), 5.f * Flash);
        if (!bSeen) { Bolts[BoltOn]->SetVisibility(false); BoltOn = INDEX_NONE; }
    }
    if (FlashAge > .75f) FlashAge = -1.f;
    return Flash;
}

void UPalmSkyGlow::Strike(UWorld& World)
{
    const APlayerController* const PC = World.GetFirstPlayerController();
    if (Bolts.IsEmpty() || !PC || !PC->PlayerCameraManager || FlashAge >= 0.f) return;
    const FVector Camera = PC->PlayerCameraManager->GetCameraLocation();
    const double Yaw = PC->PlayerCameraManager->GetCameraRotation().Yaw + FMath::FRandRange(-38.f, 38.f), Away = FMath::FRandRange(210000.f, 340000.f);
    const FVector Where = FVector(Camera.X, Camera.Y, 0.) + FRotator(0., Yaw, 0.).Vector() * Away;
    BoltOn = Strikes % Bolts.Num();
    FlashAge = 0.f;
    Flash = 1.f;
    ++Strikes;
    BoltHolder->SetActorLocationAndRotation(Where, FRotator(0., Yaw, 0.));
    Glows[Shells.Num() + BoltOn]->SetVectorParameterValue(TEXT("Tint"), FLinearColor(1.5f, 1.8f, 3.2f, 1.f));
    Glows[Shells.Num() + BoltOn]->SetScalarParameterValue(TEXT("Glow"), 5.f);
    Bolts[BoltOn]->SetVisibility(true);
    PalmCity::Happened(&World, EPalmEvent::Lightning, Where, FMath::Clamp(float(270000. / Away), .7f, 1.3f));
    UE_LOG(LogTemp, Display, TEXT("PALM_LIGHTNING strike=%d metres=%.0f bolt=%d"), Strikes, Away / 100., BoltOn);
}

void UPalmSkyGlow::Hide()
{
    if (Bolts.IsValidIndex(BoltOn)) Bolts[BoltOn]->SetVisibility(false);
    BoltOn = INDEX_NONE;
    FlashAge = -1.f;
    Flash = 0.f;
    HideShells();
}

void UPalmSkyGlow::HideShells()
{
    if (!bShown) return;
    bShown = false;
    for (int32 I = 0; I < Shells.Num(); ++I)
    {
        if (Shells[I]) Shells[I]->SetVisibility(false);
        Shown[I] = FLinearColor(0.f, 0.f, 0.f, 0.f);
    }
    if (UStaticMeshComponent* Sky = Dome.Get()) Sky->SetTranslucentSortPriority(DomeWas);
    Dome.Reset();
    UE_LOG(LogTemp, Display, TEXT("PALM_SKYGLOW off"));
}

FString UPalmSkyGlow::Status() const
{
    return FString::Printf(TEXT("glow=%d low=%.2f sun=%.2f belt=%.2f halo=%.2f disc=%.2f high=%.2f stars=%.2f moon=%.2f clouds=%.2f veil=%.2f up=%.1f strikes=%d"), bShown ? 1 : 0, Shown[9].GetLuminance(), Shown[0].GetLuminance(), Shown[1].GetLuminance(),
        Shown[2].GetLuminance(), Shown[3].GetLuminance(), Shown[4].GetLuminance(), Shown[5].GetLuminance(), Shown[6].GetLuminance(), Shown[8].GetLuminance(), Shown[10].GetLuminance(), UpShown, Strikes);
}
