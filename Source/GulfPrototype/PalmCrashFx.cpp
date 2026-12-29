#include "PalmCrashFx.h"
#include "PalmArmoryStock.h"

#include "PalmBlastFx.h"
#include "PalmCarWreck.h"
#include "PalmCityState.h"
#include "PalmDent.h"
#include "PalmImpactFeedback.h"
#include "PalmMapBeachPalms.h"
#include "PalmPaper.h"
#include "PalmPuffs.h"
#include "PalmSound.h"
#include "PalmVehicle.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Components/DecalComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/HitResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Math/RotationMatrix.h"
#include "Misc/PackageName.h"
#include "StaticMeshResources.h"

namespace
{
int32 GCrashFx = 1;
FAutoConsoleVariableRef CVarCrashFx(TEXT("palm.CrashFx"), GCrashFx,
    TEXT("1 = crashes throw sparks, glass, flakes of paint and pieces that stay on the road, and broken cars steam, leak and burn; 0 = none of it."), ECVF_Default);
int32 GCarDents = 1;
FAutoConsoleVariableRef CVarCarDents(TEXT("palm.CarDents"), GCarDents,
    TEXT("1 = dents are of sheet metal: a post cuts a notch, a wall pushes the nose in, the bonnet buckles behind it, light blows show; 0 = as before, smooth dishes with ripples."), ECVF_Default);

// The furniture of the streets by its roles, as PalmWestEnd has it: 5 is a hydrant.
struct FPipeRow { int32 Role; const TCHAR* Path; };
const FPipeRow PipeRows[] = {
#define PALM_DRESS_PART(Role, Path) {Role, TEXT(Path)},
#include "PalmMapBeach_Dress.inl"
    {-1, nullptr}};

constexpr float ChipSight = 6500.f;         // cm from the camera within which pieces are thrown at all
constexpr float EmberSight = 6000.f;        // and within which a blast throws all of its sparks; at twice that it throws none
constexpr int32 SparkRoom = 180;
// The dials of the car paint that make it dull, and what they stand at when it is burnt.
const TCHAR* const DullDials[] = { TEXT("Car Paint Metallic"), TEXT("Clear Coat Top Roughness"), TEXT("Bottom Roughness_01"), TEXT("Bottom Roughness_02"), TEXT("Final Flake Brightness") };
constexpr float DullBurnt[] = { .04f, .8f, .85f, .9f, 0.f };

FTransform ChipHidden(const FVector& At) { return FTransform(FQuat::Identity, At, FVector(.001)); }

static UStaticMesh* StreetMesh(UObject* Outer, UMaterialInterface* Skin, const TArray<FVector3f>& P,
    const TArray<FVector3f>& N, const TArray<FVector2f>& Uv, TArray<uint32>& Index)
{
    UStaticMesh* Mesh = NewObject<UStaticMesh>(Outer, NAME_None, RF_Transient);
    Mesh->NeverStream = Mesh->bDoFastBuild = true;
    Mesh->bSupportRayTracing = false;
    Mesh->SetRenderData(MakeUnique<FStaticMeshRenderData>());
    FStaticMeshRenderData& Data = *Mesh->GetRenderData();
    Data.AllocateLODResources(1);
    FStaticMeshLODResources& Lod = Data.LODResources[0];
    Lod.VertexBuffers.PositionVertexBuffer.Init(P.Num());
    Lod.VertexBuffers.StaticMeshVertexBuffer.Init(P.Num(), 1);
    Lod.VertexBuffers.ColorVertexBuffer.Init(P.Num());
    Lod.bHasColorVertexData = true;
    FBox Box(ForceInit);
    for (int32 I = 0; I < P.Num(); ++I)
    {
        Lod.VertexBuffers.PositionVertexBuffer.VertexPosition(I) = P[I];
        const FVector3f Tx = FVector3f::CrossProduct(FMath::Abs(N[I].Y) < .9f ? FVector3f::RightVector : FVector3f::ForwardVector, N[I]).GetSafeNormal();
        Lod.VertexBuffers.StaticMeshVertexBuffer.SetVertexTangents(I, Tx, FVector3f::CrossProduct(N[I], Tx), N[I]);
        Lod.VertexBuffers.StaticMeshVertexBuffer.SetVertexUV(I, 0, Uv[I]);
        Lod.VertexBuffers.ColorVertexBuffer.VertexColor(I) = FColor::White;
        Box += FVector(P[I]);
    }
    Mesh->GetStaticMaterials().Add_GetRef(FStaticMaterial(Skin, TEXT("Torn"))).UVChannelData = FMeshUVChannelInfo(1.f);
#if WITH_EDITOR
    Mesh->GetSectionInfoMap().Set(0, 0, FMeshSectionInfo(0));
#endif
    FStaticMeshSection& Section = Lod.Sections.AddDefaulted_GetRef();
    Section.MaterialIndex = 0;
    Section.FirstIndex = 0; Section.NumTriangles = Index.Num() / 3;
    Section.MinVertexIndex = 0; Section.MaxVertexIndex = P.Num() - 1;
    Section.bEnableCollision = false; Section.bCastShadow = true;
    Lod.IndexBuffer.SetIndices(Index, EIndexBufferStride::AutoDetect);
    Data.Bounds = FBoxSphereBounds(Box);
    Data.ScreenSize[0].Default = 1.f;
    Mesh->InitResources();
    Mesh->CalculateExtendedBounds();
    return Mesh;
}

// Only one small lathe mesh is shared by every ejected case. Roll it
// around X, so the existing debris solver can lay it down on its side.
static UStaticMesh* EjectedCase(UObject* Outer, UMaterialInterface* Skin)
{
    constexpr int32 Count = 12;
    const FVector2f Profile[] = { {-1.7f, .001f}, {-1.7f, .6f}, {-1.52f, .6f}, {-1.47f, .49f},
        {-1.34f, .49f}, {-1.27f, .56f}, {1.63f, .53f}, {1.68f, .46f}, {1.42f, .44f}, {1.42f, .001f} };
    TArray<FVector3f> P, N;
    TArray<FVector2f> Uv;
    TArray<uint32> Indices;
    for (int32 K = 1; K < int32(UE_ARRAY_COUNT(Profile)); ++K)
    {
        const FVector2f Edge = Profile[K] - Profile[K-1];
        const int32 First = P.Num();
        for (int32 J = 0; J <= Count; ++J)
        {
            const float Radians = 2.f * UE_PI * J / Count;
            const float Y = FMath::Cos(Radians), Z = FMath::Sin(Radians);
            for (int32 D = 0; D <= 1; ++D)
            {
                const FVector2f Point = Profile[K-1+D];
                P.Emplace(Point.X, Point.Y * Y, Point.Y * Z);
                N.Add(FVector3f(-Edge.Y, Edge.X * Y, Edge.X * Z).GetSafeNormal());
                Uv.Emplace(float(J)/Count, float(D));
            }
            if (J == Count) break;
            const uint32 A = First + J * 2;
            Indices.Append({A, A+1, A+2, A+2, A+1, A+3, A+2, A+1, A, A+3, A+1, A+2});
        }
    }
    return StreetMesh(Outer, Skin, P, N, Uv, Indices);
}

/** A torn piece of a panel with ragged edges, bowed as the bumper was that it comes from. The buffers are filled by hand: the packaged game cannot
    build a mesh from a description. Every triangle is there both ways round, so nothing depends on which way is the front. */
UStaticMesh* TornPiece(UObject* Outer, UMaterialInterface* Skin, int32 Seed, double Long, double Wide, double Bow, double Thick)
{
    constexpr int32 Nx = 9, Ny = 4;
    FRandomStream R(Seed);
    double X[Nx], Low[Nx], High[Nx];
    for (int32 I = 0; I < Nx; ++I)
    {
        const double U = 2. * I / (Nx - 1) - 1.;
        X[I] = .5 * Long * (U + (I > 0 && I < Nx - 1 ? R.FRandRange(-.07f, .07f) : 0.f));
        const double Taper = FMath::Max(.16, FMath::Sqrt(FMath::Max(0., 1. - U * U * U * U)));
        Low[I] = -.5 * Wide * Taper * R.FRandRange(.5f, 1.f);
        High[I] = .5 * Wide * Taper * R.FRandRange(.5f, 1.f);
    }
    TArray<FVector3f> P, N;
    TArray<FVector2f> Uv;
    TArray<uint32> Index;
    const auto Face = [&Index](uint32 A, uint32 B, uint32 C) { Index.Append({ A, B, C, A, C, B }); };
    const auto Skin2 = [&](double Side)
    {
        const uint32 First = P.Num();
        for (int32 I = 0; I < Nx; ++I)
            for (int32 J = 0; J < Ny; ++J)
            {
                const double Px = X[I], Py = FMath::Lerp(Low[I], High[I], double(J) / (Ny - 1));
                const double Z = Bow * (.55 - 4. * Px * Px / (Long * Long)) - 1.8 * Bow * Py * Py / (Wide * Wide);
                const FVector Up = FVector(8. * Bow * Px / (Long * Long), 3.6 * Bow * Py / (Wide * Wide), 1.).GetSafeNormal();
                P.Add(FVector3f(FVector(Px, Py, Z) + Up * (.5 * Thick * Side)));
                N.Add(FVector3f(Up * Side));
                Uv.Add(FVector2f(float(Px / Long + .5), float(Py / Wide + .5)));
            }
        for (int32 I = 0; I + 1 < Nx; ++I)
            for (int32 J = 0; J + 1 < Ny; ++J)
            {
                const uint32 A = First + I * Ny + J;
                Face(A, A + 1, A + Ny); Face(A + 1, A + Ny + 1, A + Ny);
            }
        return First;
    };
    const uint32 Top = Skin2(1.), Bottom = Skin2(-1.);
    TArray<uint32> Rim;
    for (int32 I = 0; I < Nx; ++I) Rim.Add(I * Ny);
    for (int32 J = 1; J < Ny; ++J) Rim.Add((Nx - 1) * Ny + J);
    for (int32 I = Nx - 2; I >= 0; --I) Rim.Add(I * Ny + Ny - 1);
    for (int32 J = Ny - 2; J > 0; --J) Rim.Add(J);
    for (int32 K = 0; K < Rim.Num(); ++K)
    {
        const uint32 A = Rim[K], B = Rim[(K + 1) % Rim.Num()];
        const FVector3f Corners[4] = { P[Top + A], P[Top + B], P[Bottom + B], P[Bottom + A] };
        FVector3f Out = FVector3f::CrossProduct(Corners[1] - Corners[0], Corners[3] - Corners[0]).GetSafeNormal();
        if (FVector3f::DotProduct(Out, FVector3f(Corners[0].X, Corners[0].Y, 0.f)) < 0.f) Out = -Out;
        const uint32 First = P.Num();
        for (const FVector3f& Corner : Corners) { P.Add(Corner); N.Add(Out); Uv.Add(FVector2f::ZeroVector); }
        Face(First, First + 1, First + 2); Face(First, First + 2, First + 3);
    }

    return StreetMesh(Outer, Skin, P, N, Uv, Index);
}
}

int32 UPalmCrashFx::Lifted = 0;

bool UPalmCrashFx::Folds() { return GCarDents != 0; }

UPalmCrashFx* UPalmCrashFx::In(const UObject* Context)
{
    const UWorld* World = Context ? Context->GetWorld() : nullptr;
    UPalmCrashFx* Self = World && GCrashFx ? World->GetSubsystem<UPalmCrashFx>() : nullptr;
    return Self && Self->bReady ? Self : nullptr;
}

struct FPalmCrashLay : public FTickFunction
{
    TWeakObjectPtr<UPalmCrashFx> Fx;
    virtual void ExecuteTick(float Dt, ELevelTick Type, ENamedThreads::Type, const FGraphEventRef&) override { if (UPalmCrashFx* const Mine = Fx.Get(); Mine && Type != LEVELTICK_ViewportsOnly) Mine->Lay(Dt); }
    virtual FString DiagnosticMessage() override { return TEXT("PalmCrashLay"); }
};

void UPalmCrashFx::Lay(float Dt)
{
    if (Dt <= 0.f || !UPalmDents::In(this)) return;           // with the old dents Cars() does it, late as it always was
    for (FHurt& H : HurtList) if (USceneComponent* const Model = H.Car.IsValid() ? H.Model.Get() : nullptr) Hop(H, *Model, Dt);
}

void UPalmCrashFx::OnWorldBeginPlay(UWorld& World)
{
    Super::OnWorldBeginPlay(World);
    if (World.GetNetMode() == NM_DedicatedServer) return;
    const double T0 = FPlatformTime::Seconds();
    UStaticMesh* Chip = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/PalmHeat/Destruction/SM_ImpactChip.SM_ImpactChip"));
    UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    UMaterialInterface* Hard = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/Destruction/M_ImpactChip.M_ImpactChip"));
    UMaterialInterface* Glow = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/HotelNew/M_LB_Spark.M_LB_Spark"));
    Smear = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmDetail/M_PalmStain.M_PalmStain"), nullptr, LOAD_NoWarn | LOAD_Quiet);
    Sheet = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
    Wet = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/CityBeachStrip/Materials/Decals/Puddles/MI_RoadPuddle02.MI_RoadPuddle02"));
    if (!Chip || !Cube || !Hard || !Glow)
    {
        UE_LOG(LogTemp, Display, TEXT("PALM_CRASH_FX ready=0 chip=%d cube=%d hard=%d glow=%d"), Chip ? 1 : 0, Cube ? 1 : 0, Hard ? 1 : 0, Glow ? 1 : 0);
        return;
    }
    FActorSpawnParameters Params;
    Params.ObjectFlags |= RF_Transient;
    AActor* Holder = World.SpawnActor<AActor>(Params);
    if (!Holder) return;
    auto* Root = NewObject<USceneComponent>(Holder, NAME_None, RF_Transient);
    Holder->SetRootComponent(Root);
    Root->RegisterComponent();
    const auto Cards = [&](UStaticMesh* Mesh, UMaterialInterface* Skin, int32 Room)
    {
        auto* Part = NewObject<UInstancedStaticMeshComponent>(Holder, NAME_None, RF_Transient);
        Holder->AddInstanceComponent(Part);
        Part->SetMobility(EComponentMobility::Movable);
        Part->SetupAttachment(Root);
        Part->SetStaticMesh(Mesh);
        Part->SetMaterial(0, Skin);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetGenerateOverlapEvents(false);
        Part->SetCanEverAffectNavigation(false);
        Part->SetCastShadow(false);
        Part->SetVisibleInRayTracing(false);
        Part->SetAffectDistanceFieldLighting(false);
        TArray<FTransform> All;
        All.Init(ChipHidden(FVector::ZeroVector), Room);
        Part->AddInstances(All, false, true);
        Part->SetVisibility(false);
        Part->RegisterComponent();
        return Part;
    };

    UStaticMesh* Shard = TornPiece(this, Hard, 71, 30., 11., 4.6, .9);
    UStaticMesh* Flake = TornPiece(this, Hard, 29, 11., 7.5, 1.1, .22);
    UStaticMesh* Frond = TornPiece(this, Hard, 53, 46., 5., 3., .3);
    UStaticMesh* Case = EjectedCase(this, Hard);
    Kept.Add(Shard); Kept.Add(Flake); Kept.Add(Frond); Kept.Add(Case);
    struct FKind { UStaticMesh* Mesh; FLinearColor Tint; float Rough, Metal; int32 Room; float HalfThick, Bounce, Grip; };
    const FKind Kinds[PoolCount] = {
        { Chip,  FLinearColor(.50f, .66f, .64f), .21f, .30f, 170, .55f, .38f, .62f },        // the windows crumble into little cubes; smoother ones would flash like lamps
        { Shard, FLinearColor(.028f, .029f, .031f), .52f, 0.f, 46, 2.6f, .30f, .52f },
        { Chip,  FLinearColor(.50f, .49f, .47f), .27f, 1.f, 44, .55f, .40f, .60f },
        { Chip,  FLinearColor(.42f, .010f, .008f), .2f, .1f, 44, .55f, .36f, .58f },
        { Chip,  FLinearColor(.60f, .20f, .012f), .2f, .1f, 26, .55f, .36f, .58f },
        { Frond, FLinearColor(.21f, .135f, .055f), .82f, 0.f, 52, 1.4f, .12f, .30f },
        { Flake, FLinearColor(.2f, .2f, .2f), .30f, .25f, 46, .6f, .18f, .40f }, { Flake, FLinearColor(.2f, .2f, .2f), .30f, .25f, 46, .6f, .18f, .40f },
        { Flake, FLinearColor(.2f, .2f, .2f), .30f, .25f, 46, .6f, .18f, .40f }, { Flake, FLinearColor(.2f, .2f, .2f), .30f, .25f, 46, .6f, .18f, .40f },
        { Chip,  FLinearColor(.50f, .66f, .64f), .21f, .30f, 420, .55f, .38f, .62f },     // whole windows: two of them, and what lies there of the last ones
        { Case, FLinearColor(.79f, .41f, .113f), .255f, .84f, 44, .58f, .34f, .61f } };
    for (int32 I = 0; I < PoolCount; ++I)
    {
        const FKind& K = Kinds[I];
        FPool& Pool = Pools[I];
        UMaterialInstanceDynamic* Skin = UMaterialInstanceDynamic::Create(Hard, this);
        Skin->SetVectorParameterValue(TEXT("Tint"), K.Tint);
        Skin->SetScalarParameterValue(TEXT("Roughness"), K.Rough);
        Skin->SetScalarParameterValue(TEXT("Metallic"), K.Metal);
        Pool.Skin = Skin;
        Pool.Tint = K.Tint;
        Pool.HalfThick = K.HalfThick; Pool.Bounce = K.Bounce; Pool.Grip = K.Grip;
        Pool.Chips.SetNum(K.Room);
        Pool.Places.Init(ChipHidden(FVector::ZeroVector), K.Room);
        Pool.Part = Cards(K.Mesh, Skin, K.Room);
    }
    // The pieces of a bumper are big enough to be missed a shadow.
    if (Pools[Plastic].Part.IsValid()) Pools[Plastic].Part->SetCastShadow(true);
    for (TWeakObjectPtr<UInstancedStaticMeshComponent>* const Each : { &Hot, &Cool, &Dying })
    {
        UMaterialInstanceDynamic* Skin = UMaterialInstanceDynamic::Create(Glow, this);
        Kept.Add(Skin);
        *Each = Cards(Cube, Skin, SparkRoom);
    }
    auto* Light = NewObject<UPointLightComponent>(Holder, NAME_None, RF_Transient);
    Holder->AddInstanceComponent(Light);
    Light->SetMobility(EComponentMobility::Movable);
    Light->SetupAttachment(Root);
    Light->SetIntensityUnits(ELightUnits::Candelas);
    Light->SetUseInverseSquaredFalloff(true);
    Light->SetAttenuationRadius(420.f);
    Light->SetSourceRadius(16.f);
    Light->SetLightColor(FLinearColor(1.f, .5f, .17f));
    Light->SetCastShadows(false);
    Light->SetCastRaytracedShadows(ECastRayTracedShadow::Disabled);
    Light->SetVolumetricScatteringIntensity(0.f);
    Light->SetSpecularScale(.4f);
    Light->SetIntensity(0.f);
    Light->SetVisibility(false);
    Light->RegisterComponent();
    Lamp = Light;
    bReady = true;
    Lays = MakeShared<FPalmCrashLay>();
    Lays->Fx = this;
    Lays->TickGroup = Lays->EndTickGroup = TG_PostPhysics;
    Lays->bCanEverTick = Lays->bStartWithTickEnabled = true;
    Lays->RegisterTickFunction(World.PersistentLevel);
    UE_LOG(LogTemp, Display, TEXT("PALM_CRASH_FX ready=1 on=%d puddle=%d ms=%.1f"), GCrashFx, Wet ? 1 : 0, (FPlatformTime::Seconds() - T0) * 1000.);
}

void UPalmCrashFx::Deinitialize()
{
    if (Lays) Lays->UnRegisterTickFunction();
    Lays.Reset();
    for (const FHurt& H : HurtList) if (H.bLaid) --Lifted;
    HurtList.Reset();
    Super::Deinitialize();
}

float UPalmCrashFx::Near(const FVector& At) const
{
    const auto* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0);
    if (!Cam) return 0.f;
    const float Share = 1.f - FMath::Clamp((float(FVector::Dist(At, Cam->GetCameraLocation())) - .45f * ChipSight) / (.55f * ChipSight), 0.f, 1.f);
    return Share * (PalmCity::Now(this).Late > .2f ? .55f : 1.f);
}

void UPalmCrashFx::GroundRound(const FVector& At, FGround& Out, const FVector& Ahead) const
{
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmCrashFx), false);
    const auto Ask = [&](const FVector& Off)
    {
        const FVector From = At + Off + FVector(0., 0., 70.);
        FHitResult Hit;
        const bool bHit = GetWorld()->LineTraceSingleByObjectType(Hit, From, From - FVector(0., 0., 420.), FCollisionObjectQueryParams(ECC_WorldStatic), Query)
            && !Hit.bStartPenetrating && Hit.ImpactNormal.Z > .5;
        if (bHit) Out.Add(Hit.ImpactPoint);
        else if (Out.Num()) Out.Add(FVector(From.X, From.Y, Out[0].Z));
        else Out.Add(FVector(From.X, From.Y, At.Z - 60.));
    };
    for (const FVector2D& Off : { FVector2D(0., 0.), FVector2D(170., 0.), FVector2D(-170., 0.), FVector2D(0., 170.), FVector2D(0., -170.) }) Ask(FVector(Off, 0.));
    // What flies on past a post may come down on the other side of a kerb.
    if (!Ahead.IsNearlyZero()) for (const double Far : { 340., 700., 1150. }) Ask(Ahead * Far);
}

UPalmCrashFx::FPool* UPalmCrashFx::PaintPool(const FLinearColor& Tint)
{
    FPool* Best = nullptr;
    for (int32 I = Paint0; I <= Paint3; ++I)
    {
        FPool& Pool = Pools[I];
        if (Pool.Used > 0. && FMath::Abs(Pool.Tint.R - Tint.R) + FMath::Abs(Pool.Tint.G - Tint.G) + FMath::Abs(Pool.Tint.B - Tint.B) < .035f) return &Pool;
        if (!Best || Pool.Used < Best->Used) Best = &Pool;
    }
    if (Best && Best->Skin.IsValid())
    {
        Best->Tint = Tint;
        Best->Skin->SetVectorParameterValue(TEXT("Tint"), Tint);
        for (FChip& C : Best->Chips) C.State = 0;       // what lay there was of another colour
        for (FTransform& P : Best->Places) P.SetScale3D(FVector(.001));
        Best->Flying = 0;
        Best->bStale = true;
    }
    return Best;
}

void UPalmCrashFx::Throw(FPool& Pool, const FThrow& From, int32 Count, float SizeLow, float SizeHigh, float Spread, float Lift, const FVector& Shape)
{
    if (!Pool.Part.IsValid() || Count <= 0) return;
    const double Now = GetWorld()->GetTimeSeconds();
    Pool.Used = Now + 1.;
    const FVector Side = FVector::CrossProduct(FVector::UpVector, From.Normal).GetSafeNormal(UE_SMALL_NUMBER, FVector::RightVector);
    const float Hard = FMath::Clamp(From.Closing / 1700.f, .16f, 1.3f);
    const FVector Along = FVector::VectorPlaneProject(From.Motion, From.Normal), Into = From.Motion - Along;
    for (int32 I = 0; I < FMath::Min(Count, Pool.Chips.Num()); ++I)
    {
        FChip& C = Pool.Chips[Pool.Next];
        Pool.Next = (Pool.Next + 1) % Pool.Chips.Num();
        const float Fan = Rng.FRandRange(-1.f, 1.f);
        const bool bUp = From.High > 0.f && Rng.FRand() < .45f;
        C = FChip();
        C.State = 1;
        C.Born = Now;
        C.X = From.At + From.Off + Side * (Fan * 26.) + From.Normal * Rng.FRandRange(5.f, 22.f) + FVector(0., 0., Rng.FRandRange(-14.f, 20.f));
        C.V = Side * (Fan * Spread * (.35 + Hard)) + From.Normal * (Rng.FRandRange(.05f, .5f) * Spread * (.3 + .6 * Hard))
            + FVector(0., 0., Lift * Rng.FRandRange(.15f, 1.f) * (.45 + .6 * Hard)) + Along * Rng.FRandRange(.3f, .8f);
        if (bUp) C.V += Side * (From.High * Rng.FRandRange(-.45f, .45f)) + FVector(0., 0., From.High * Rng.FRandRange(.45f, 1.f));
        // Whatever leaves the car beside a post goes on the way the car went.
        const float Past = FMath::Abs(Fan) > .3f ? Rng.FRandRange(.08f, .5f) * (bUp ? .45f : 1.f) : 0.f;
        C.V += Into * FMath::Max(Past, From.Carry * Rng.FRandRange(.5f, 1.1f));
        C.Face = From.At; C.Out = From.Normal; C.Wall = From.Wall;
        C.Axis = Rng.VRand();
        C.Q = FQuat(FVector(Rng.VRand()), Rng.FRandRange(-UE_PI, UE_PI));
        C.Scale = Shape * Rng.FRandRange(SizeLow, SizeHigh) * FVector(Rng.FRandRange(.75f, 1.25f), Rng.FRandRange(.75f, 1.25f), 1.);
        C.Spin = Rng.FRandRange(5.f, 24.f) * (Rng.FRand() < .5f ? -1.f : 1.f) / FMath::Max(1.f, FMath::Sqrt(float(C.Scale.GetMax())));
        C.Drag = Pool.Grip < .5f ? 1.3f : .25f;         // flakes of paint sail, the rest falls
        const double Up = FMath::Max(0., C.V.Z), Air = (Up + FMath::Sqrt(Up * Up + 2. * 980. * 60.)) / 980.;
        const FVector Lands = C.X + C.V * ((1. - FMath::Exp(-C.Drag * Air)) / C.Drag);
        double Best = UE_BIG_NUMBER;
        for (const FVector& G : From.Ground)
            if (const double D = FVector::DistSquared2D(G, Lands); D < Best) { Best = D; C.Floor = float(G.Z); }
    }
    Pool.Flying = 0;
    for (const FChip& C : Pool.Chips) Pool.Flying += C.State == 1;
}

void UPalmCrashFx::Pane(TConstArrayView<FVector> Spots, const FVector& Out, const FVector& Motion, const APalmVehicle& Car)
{
    const float Close = Spots.Num() ? Near(Spots[0]) : 0.f;
    if (Close <= .02f) return;
    FThrow From;
    From.Normal = Out; From.Motion = Motion * .75; From.Closing = 260.f; From.Carry = .8f;
    GroundRound(Spots[0] + Out * 40., From.Ground);
    for (const FVector& Spot : Spots)
    {
        From.At = Spot;
        const int32 Count = FMath::CeilToInt32(14.f * Close), First = Pools[Crumb].Next;
        Throw(Pools[Crumb], From, Count, .32f, 1.f, 150.f, 90.f, FVector(.8, 1.2, 1.1));
        for (int32 I = 0; I < Count && Pools[Crumb].Part.IsValid(); ++I) Pools[Crumb].Chips[(First + I) % Pools[Crumb].Chips.Num()].On = &Car;
    }
}

/** A palm that a car runs into gets a shake: bark flies where it was struck, and dry leaves come down out of its crown for some seconds. */
void UPalmCrashFx::Shed(const UPrimitiveComponent& Palm, const FThrow& Hit, int32 Count)
{
    FPool& Dry = Pools[Leaf];
    if (!Dry.Part.IsValid() || Count <= 0) return;
    Throw(Dry, Hit, Count / 2, .6f, 1.2f, 300.f, 280.f, FVector(.3, 1.5, 1.5));
    const FVector Side = FVector::CrossProduct(FVector::UpVector, Hit.Normal).GetSafeNormal(UE_SMALL_NUMBER, FVector::RightVector);
    const double Foot = Hit.Ground.Num() ? Hit.Ground[0].Z : Hit.At.Z - 60., Top = FMath::Clamp(Palm.Bounds.GetBox().Max.Z, Foot + 350., Foot + 900.);
    for (int32 I = 0; I < Count; ++I)
    {
        FChip& C = Dry.Chips[Dry.Next];
        Dry.Next = (Dry.Next + 1) % Dry.Chips.Num();
        // To both sides of the car and behind the trunk: nothing here would stop them at the roof.
        const double Out = Rng.FRand() < .5f ? -1. : 1.;
        C = FChip();
        C.State = 1;
        C.Born = GetWorld()->GetTimeSeconds();
        C.X = FVector(Hit.At.X, Hit.At.Y, Top) + Side * (Out * Rng.FRandRange(120.f, 330.f)) + Hit.Normal * Rng.FRandRange(-260.f, 230.f) + FVector(0., 0., Rng.FRandRange(-60.f, 230.f));
        C.V = Side * (Out * Rng.FRandRange(0.f, 90.f)) - FVector(0., 0., Rng.FRandRange(20.f, 260.f));
        C.Axis = Rng.VRand();
        C.Q = FQuat(FVector(Rng.VRand()), Rng.FRandRange(-UE_PI, UE_PI));
        C.Spin = Rng.FRandRange(1.5f, 5.f) * (Rng.FRand() < .5f ? -1.f : 1.f);
        C.Scale = FVector(Rng.FRandRange(.55f, 1.2f), Rng.FRandRange(.7f, 1.2f), 1.);
        C.Drag = Rng.FRandRange(2.6f, 4.4f);
        double Best = UE_BIG_NUMBER;
        for (const FVector& G : Hit.Ground)
            if (const double D = FVector::DistSquared2D(G, C.X); D < Best) { Best = D; C.Floor = float(G.Z); }
        ++Dry.Flying;
    }
}

/** The light of the sparks. There is one for all of them, and the brightest have it. */
void UPalmCrashFx::Glint(const FVector& At, float Bright)
{
    UPointLightComponent* Light = Lamp.Get();
    if (!Light || Bright < Lit) return;
    Lit = Bright;
    Light->SetWorldLocation(At);
}

void UPalmCrashFx::Flicker(float Dt)
{
    UPointLightComponent* Light = Lamp.Get();
    if (!Light || (Lit <= 0.f && !Light->GetVisibleFlag())) return;
    Lit = Lit > .04f ? Lit * FMath::Exp(-8.f * Dt) : 0.f;
    // Under the sun nobody would see it.
    FPalmBlastFxLight Row;
    Row.Day = 0.f; Row.Sunset = 90.f; Row.Night = 2.2f;
    const UPalmBlastFx* Blast = GetWorld()->GetSubsystem<UPalmBlastFx>();
    const float Now = Lit * UPalmBlastFx::LightPeak(Row, Blast ? Blast->DayShare() : .05f) * Rng.FRandRange(.65f, 1.35f);
    const bool bShow = Now > .01f;
    if (bShow) Light->SetIntensity(Now);
    if (bShow != Light->GetVisibleFlag()) Light->SetVisibility(bShow);
}

void UPalmCrashFx::Round(const ACharacter& Shooter, const FVector& From, const FVector& Stop, int32 Gun, bool bTrace)
{
    const FVector Travel = Stop - From;
    const float Span = float(Travel.Size());
    if (Span < 1.f || !PalmArmory::RangeSafe(Gun)) return;
    const FVector Way = Travel / Span;
    if (bTrace && Span > 315.f && Streaks.Num() < 16)
        Streaks.Add({From, Way, FMath::Min(Span - 9.f, 4200.f)});

    // A brief wisp remains after the bright frame. Keep it tied to the
    // muzzle in world space and out of the camera, never beyond a hit.
    const auto* Lens = UGameplayStatics::GetPlayerCameraManager(this, 0);
    const double Range = Lens ? FVector::Distance(From,Lens->GetCameraLocation()) : 1.e6;
    if (Gun!=PalmArmory::Hush && Range > 140. && Range < 2400. && Span > 85.)
        if (UPalmPuffs* Smoke = UPalmPuffs::In(this))
        {
            const bool Large = Gun==1 || PalmArmory::Shells(Gun) || PalmArmory::Precision(Gun);
            const float Size = FMath::Min(float(Range)*.041f, Large ? 22.f : 14.f);
            FPalmPuff Cloud;
            Cloud.At = From+Way*7.;
            Cloud.V = Way*(Large ? 136. : 81.)+FVector(0.,0.,46.);
            Cloud.Cloud = Smoke->NewCloud();
            Cloud.Delay = .025f;
            Cloud.Width = Size;
            Cloud.Grow = Size*4.7f;
            Cloud.Life = Large ? .39f : .24f;
            Cloud.Opacity = Large ? .14f : .078f;
            Cloud.Dark = .24f;
            Cloud.DarkTo = .015f;
            Cloud.Drag = 5.6f;
            Cloud.Rise = 39.f;
            Smoke->Add(Cloud);
        }

    // The revolver retains its brass. The pump has a separate sound cycle.
    FPool& Pool = Pools[Brass];
    if (Gun == 1 || PalmArmory::Shells(Gun) || Pool.Chips.IsEmpty() || !Pool.Part.IsValid()) return;
    if (Range > 1450.) return;
    const FVector Side = FVector::CrossProduct(FVector::UpVector, Way).GetSafeNormal();
    const double Rear=Gun==PalmArmory::Support || Gun==PalmArmory::Marksman ? 51. :
        Gun==3 ? 41. : Gun==2 || Gun==PalmArmory::Triple ? 22. : Gun==PalmArmory::Hush ? 26. : 12.;
    const FVector At = From - Way * Rear + Side * 4.;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmCaseDrop), false, &Shooter);
    FHitResult Ground;
    if (!GetWorld()->LineTraceSingleByObjectType(Ground, At + Side * 91., At + Side * 91. - FVector(0.,0.,380.),
        FCollisionObjectQueryParams(ECC_WorldStatic), Query)) return;
    if (Ground.ImpactPoint.Z >= At.Z - 14.) return;
    FChip& Piece = Pool.Chips[Pool.Next];
    Pool.Next = (Pool.Next + 1) % Pool.Chips.Num();
    Piece = FChip();
    Piece.State = 1;
    Piece.Born = GetWorld()->GetTimeSeconds();
    Piece.X = At;
    Piece.Q = Way.ToOrientationQuat();
    Piece.Spin = Ejection.FRandRange(15.f, 31.f);
    Piece.Axis = Ejection.VRand();
    Piece.V = Side * Ejection.FRandRange(125.f, 233.f) - Way * Ejection.FRandRange(28.f, 91.f)
        + FVector(0., 0., Ejection.FRandRange(76.f, 158.f)) + Shooter.GetVelocity() * .75;
    Piece.Floor = float(Ground.ImpactPoint.Z);
    Piece.Scale = FVector(Gun == 3 ? 1.40 : .86, 1., 1.);
    // Clip a sideways throw against nearby cover, including the vehicle beside him.
    FHitResult Wall;
    if (GetWorld()->LineTraceSingleByChannel(Wall, At, At + Piece.V * .65, ECC_Visibility, Query))
    {
        Piece.Face = Wall.ImpactPoint;
        Piece.Out = Wall.ImpactNormal;
        Piece.Wall = 210.f;
    }
    ++Pool.Flying;
    Pool.Used = Piece.Born + 1.;
}

void UPalmCrashFx::Sparks(const FVector& At, const FVector& Way, float Pace, float Spread, int32 Count, float Floor)
{
    for (int32 I = 0; I < Count && Fires.Num() < SparkRoom + 60; ++I)
    {
        FSpark S;
        S.X = At + FVector(Rng.VRand()) * 9.;
        S.V = Way * (Pace * Rng.FRandRange(.25f, 1.f)) + FVector(Rng.VRand()) * (Spread * FMath::Sqrt(Rng.FRand())) + FVector(0., 0., Rng.FRandRange(20.f, 190.f));
        S.Full = S.Life = Rng.FRandRange(.2f, .85f);
        S.Floor = Floor;
        S.bBounced = false;
        Fires.Add(S);
    }
}

void UPalmCrashFx::Embers(const FVector& At, float Size, float Drop)
{
    const auto* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0);
    const float Away = Cam ? float(FVector::Dist(At, Cam->GetCameraLocation())) : 1.e6f;
    const float Share = (1.f - FMath::Clamp((Away - EmberSight) / EmberSight, 0.f, 1.f)) * (PalmCity::Now(this).Late > .2f ? .55f : 1.f);
    const int32 Count = FMath::Min(FMath::RoundToInt32(FMath::Clamp(.42f * Size, 60.f, 150.f) * Share), SparkRoom + 60 - Fires.Num());
    // Where nobody knows of a ground they are gone long before they have fallen as far as this.
    const float Floor = float(At.Z) - (Drop >= 0.f ? Drop : 4000.f);
    for (int32 I = 0; I < Count; ++I)
    {
        const FVector Way = FVector(Rng.VRand()) * FVector(1., 1., .75) + FVector(0., 0., .35);
        FSpark S;
        S.X = At + Way * (.15 * Size);
        S.X.Z = FMath::Max(S.X.Z, double(Floor) + 3.);
        S.V = Way * (Size * Rng.FRandRange(1.1f, 5.4f));
        S.Full = S.Life = Rng.FRandRange(.4f, 1.8f);
        S.Floor = Floor;
        S.bBounced = false;
        S.Wide = Rng.FRandRange(1.1f, 2.1f);
        Fires.Add(S);
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_CRASH_FX embers size=%.0f sparks=%d away_m=%.0f drop=%.0f"), Size, FMath::Max(0, Count), Away * .01f, Drop);
}

float UPalmCrashFx::Reach(const FVector& At, const FVector& Normal, const AActor* Car) const
{
    if (Near(At) <= .02f) return 0.f;
    const FVector Side = FVector::CrossProduct(FVector::UpVector, Normal).GetSafeNormal(UE_SMALL_NUMBER, FVector::RightVector);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmCrashFx), false, Car);
    float Out = 28.f;
    for (const double Off : { 60., -60., 150., -150. })
    {
        FHitResult Behind;
        const FVector Start = At + Side * Off + Normal * 45.;
        if (GetWorld()->LineTraceSingleByChannel(Behind, Start, Start - Normal * 110., ECC_Visibility, Query)) Out = FMath::Max(Out, float(FMath::Abs(Off)) + 35.f);
    }
    return Out;
}

void UPalmCrashFx::Face(APalmVehicle& Car, int32 Zone, float Narrow, float Shot, float Share, float Scuff)
{
    if (Zone < 0 || Zone > 3) return;
    FVector3f& Known = Mark(Car).Faces[Zone];
    const float Scratched = Known.Z;
    Known = FMath::Lerp(Known, FVector3f(FMath::Clamp(Narrow, 0.f, 1.f), FMath::Clamp(Shot, 0.f, 1.f), 0.f), FMath::Clamp(Share, 0.f, 1.f));
    Known.Z = Scratched + (1.f - Scratched) * FMath::Clamp(Scuff, 0.f, 1.f);         // a scratch does not go away under the next dent
    if (Shot <= 0.f && Folds()) UE_LOG(LogTemp, Display, TEXT("PALM_CRASH_FX dent car=%s zone=%d narrow=%.2f shot=%.2f scuff=%.2f new=%.2f"), *Car.GetName(), Zone, Known.X, Known.Y, Known.Z, Share);
}

void UPalmCrashFx::Faces(const APalmVehicle& Car, FVector3f (&Out)[4]) const
{
    if (const FMarked* Known = MarkedList.FindByPredicate([&Car](const FMarked& Each) { return Each.Car.Get() == &Car; }))
        for (int32 I = 0; I < 4; ++I) Out[I] = Known->Faces[I];
}

void UPalmCrashFx::Press(APalmVehicle& Car, USceneComponent* Model, const FVector& Size, const FVector& Way, float Deep)
{
    FHurt* H = Folds() && Deep > 1.f && Near(Car.GetActorLocation()) > .02f && !UPalmCarWreck::Reshaped(Car) ? Of(&Car, Model, Size) : nullptr;
    if (!H) return;
    UE_LOG(LogTemp, Display, TEXT("PALM_CRASH_FX lean car=%s cm=%.0f"), *Car.GetName(), Deep);
    Turn(*H, Way, FMath::Min(Deep, 75.f)); H->PressAt = Car.GetActorLocation();
    H->Deep = FMath::Min(Deep, 75.f);
}

void UPalmCrashFx::Blow(const FPalmBlow& Hit)
{
    const float Close = Near(Hit.At);
    if (Close <= .02f) return;
    const float Hard = FMath::Clamp((Hit.Closing - 230.f) / 1650.f, 0.f, 1.f);
    FThrow From;
    const bool bEnd = Hit.Zone < 2, bNose = Hit.Zone == 0;
    From.At = Hit.At; From.Normal = Hit.Normal; From.Motion = Hit.Motion; From.Closing = Hit.Closing;
    From.High = (bEnd ? 560.f : 240.f) * Hard;
    // Pieces fly past a post and come back from a wall.
    From.Wall = FMath::Max(Hit.Wall, 28.f);
    GroundRound(Hit.At + Hit.Normal * 30., From.Ground, From.Wall < 60.f ? Hit.Motion.GetSafeNormal2D() : FVector::ZeroVector);
    const float Floor = From.Ground.Num() ? float(From.Ground[0].Z) : float(Hit.At.Z - 60.);
    const FVector Side = FVector::CrossProduct(FVector::UpVector, Hit.Normal).GetSafeNormal(UE_SMALL_NUMBER, FVector::RightVector);

    const auto Some = [this, Close](float Value) { return FMath::FloorToInt32(Value * Close + Rng.FRand()); };
    int32 Crumbs = 0, Lamps = 0, Torn = 0, Flakes = 0, Bits = 0, Leaves = 0, Fire = 0;
    const bool bClear = UPalmDents::In(this) != nullptr;            // there is something to see behind the dust now
    // The lamps go first, then the bumper, then the windows.
    if (bEnd && Hit.Closing > 330.f && Hit.Fresh > .012f)
    {
        Lamps = Some(5.f + 15.f * Hard);
        Throw(Pools[bNose ? Amber : Red], From, bNose ? Lamps / 2 : Lamps, .5f, 1.3f, 330.f, 260.f, FVector(1., 1., .5));
        if (bNose) Throw(Pools[Glass], From, Lamps, .4f, .95f, 340.f, 270.f, FVector(1., 1., .8));
    }
    if (bEnd && Hit.Closing > 400.f)
    {
        Torn = Some(2.f + 12.f * Hard);
        Throw(Pools[Plastic], From, Torn, .4f, .65f + .6f * Hard, 330.f, 270.f, FVector(1., 1., 1.));
        // From forty kilometres an hour on the cover of the bumper comes off: half a metre and more of it in the colour of the car, and some of what was behind it.
        if (Hard > .53f && Close > .3f)
        {
            if (FPool* Cover = PaintPool(Hit.Paint)) Throw(*Cover, From, 1, .9f, 1.1f, 150.f, 190.f, FVector(6.2, 2., 4.));
            Throw(Pools[Plastic], From, 1, .9f, 1.15f, 190.f, 200.f, FVector(2.2, 1.15, 1.4));
        }
    }
    if (Hit.Fresh > .008f && (Hit.Closing > 190.f || Hit.Slide > 420.f))
    {
        Flakes = Some(5.f + 22.f * Hard);
        if (FPool* Paint = PaintPool(Hit.Paint)) Throw(*Paint, From, Flakes, .25f, .55f + .6f * Hard, 280.f, 250.f, FVector(1., 1., 1.));
    }
    if (Hit.Closing > 420.f)
    {
        Bits = Some(2.f + 9.f * Hard);
        Throw(Pools[Steel], From, Bits, .5f, 1.4f, 420.f, 300.f, FVector(1.2, .6, .6));
        if (const auto* Palm = Cast<UPalmTrunkShape>(Hit.Struck)) Shed(*Palm, From, Leaves = Some(8.f + 18.f * Hard));
    }
    if (Hit.Glass > .05f)
    {
        // The windscreen goes on over the bonnet when the car stops.
        FThrow Pane = From;
        Pane.Off = Hit.Normal * (bEnd ? 130. : 10.) + FVector(0., 0., bEnd ? 48. : 44.);
        Pane.Carry = bEnd ? .3f : 0.f;
        Crumbs = Some(24.f + 80.f * FMath::Min(1.f, Hit.Glass * 1.4f));
        Throw(Pools[Glass], Pane, Crumbs, .42f, 1.1f, 300.f, 240.f, FVector(.8, 1.2, 1.1));
    }
    if (Hit.Closing > 260.f || Hit.Slide > 420.f)
    {
        Fire = Some((8.f + 62.f * Hard + 20.f * FMath::Clamp((Hit.Slide - 420.f) / 1400.f, 0.f, 1.f)) * (bClear ? 1.6f : 1.f));
        const FVector Along = FVector::VectorPlaneProject(Hit.Motion, Hit.Normal);
        Sparks(Hit.At, (Hit.Normal * .35 + Along.GetSafeNormal() * .8 + FVector(0., 0., .3)).GetSafeNormal(), 160.f + .5f * float(Along.Size()), 240.f + 330.f * Hard, Fire - Fire / 4 * 2, Floor);
        // Half of them burst out to both sides and over the bonnet, or whoever drives would see none.
        for (const double Out : { -1., 1. }) Sparks(Hit.At, (Side * Out + FVector(0., 0., .75)).GetSafeNormal(), 260.f + 420.f * Hard, 120.f + 160.f * Hard, Fire / 4, Floor);
        Glint(Hit.At + Hit.Normal * 45. + FVector(0., 0., 45.), Close * (.4f + .6f * Hard));
    }
    int32 Dust = 0;
    if (UPalmPuffs* Puffs = UPalmPuffs::In(this); Puffs && Hit.Closing > 330.f)
    {
        const int32 Cloud = Puffs->NewCloud();
        Dust = Some((6.f + 14.f * Hard) * (bClear ? .45f : 1.f));
        for (int32 I = 0; I < Dust; ++I)
        {
            const float Fan = Rng.FRandRange(-1.f, 1.f);
            const bool bUp = Rng.FRand() < .34f;            // over the bonnet, where it is seen from behind
            FPalmPuff P;
            P.Cloud = Cloud;
            P.At = Hit.At + Side * (Fan * 45.) + Hit.Normal * Rng.FRandRange(0.f, 26.f) + FVector(0., 0., Rng.FRandRange(-45.f, 12.f));
            P.V = Side * (Fan * (bUp ? 90. : 240. + 520. * Hard)) + Hit.Normal * Rng.FRandRange(20.f, 130.f)
                + FVector(0., 0., bUp ? Rng.FRandRange(.55f, 1.f) * (150.f + 380.f * Hard) : Rng.FRandRange(10.f, 90.f + 110.f * Hard));
            P.Width = Rng.FRandRange(30.f, 56.f) * (.8f + .8f * Hard);
            P.Grow = Rng.FRandRange(70.f, 130.f) * (.7f + .8f * Hard);
            P.Aspect = Rng.FRandRange(.6f, .95f);
            P.Life = Rng.FRandRange(.8f, 1.5f) * (bClear ? .62f : 1.f + .8f * Hard);
            P.Opacity = Rng.FRandRange(.24f, .42f) * (bClear ? .8f : .7f + .7f * Hard);
            P.Dark = Rng.FRandRange(.12f, .5f) + (bClear ? .15f : 0.f); P.DarkTo = P.Dark * .7f;
            P.Shade = .3f;
            P.Rise = Rng.FRandRange(6.f, 34.f); P.Drag = 3.4f;
            P.Floor = Floor;
            Puffs->Add(P);
        }
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_CRASH_FX blow kmh=%.0f slide_kmh=%.0f zone=%d dent=%.3f glass=%.2f wall=%.0f lamps=%d torn=%d paint=%d steel=%d crumbs=%d leaves=%d sparks=%d dust=%d share=%.2f"),
        Hit.Closing * .036f, Hit.Slide * .036f, Hit.Zone, Hit.Fresh, Hit.Glass, From.Wall, Lamps, Torn, Flakes, Bits, Crumbs, Leaves, Fire, Dust, Close);
}

void UPalmCrashFx::Scrape(USceneComponent* Model, const FVector& At, const FVector& Normal, const FVector& Along, const FLinearColor& Paint)
{
    if (!Model || Along.SizeSquared() < FMath::Square(240.) || Near(At) <= .02f) return;
    FSlide* S = SlideList.FindByPredicate([Model](const FSlide& Each) { return !Each.bDrag && Each.Model.Get() == Model; });
    if (!S)
    {
        if (SlideList.Num() >= 6) return;
        S = &SlideList.AddDefaulted_GetRef();
        UE_LOG(LogTemp, Display, TEXT("PALM_CRASH_FX scrape kmh=%.0f"), Along.Size() * .036);
    }
    S->Model = Model;
    S->Local = Model->GetComponentTransform().InverseTransformPosition(At);
    S->Normal = Normal; S->Along = Along; S->Paint = Paint;
    S->Until = GetWorld()->GetTimeSeconds() + .16;
}

void UPalmCrashFx::Drag(USceneComponent* Model, const FVector& At, const FVector& Along)
{
    if (!Model || Near(At) <= .02f) return;
    FSlide* S = SlideList.FindByPredicate([Model](const FSlide& Each) { return Each.bDrag && Each.Model.Get() == Model; });
    if (!S)
    {
        if (SlideList.Num() >= 6) return;
        S = &SlideList.AddDefaulted_GetRef();
        S->bDrag = true;
    }
    S->Model = Model;
    S->Local = Model->GetComponentTransform().InverseTransformPosition(At);
    S->Normal = FVector::UpVector; S->Along = Along;
    S->Until = GetWorld()->GetTimeSeconds() + .12;
}

UPalmCrashFx::FHurt* UPalmCrashFx::Of(AActor* Car, USceneComponent* Model, const FVector& Size)
{
    if (!Car || !Model) return nullptr;
    FHurt* H = HurtList.FindByPredicate([Car](const FHurt& Each) { return Each.Car.Get() == Car; });
    if (!H)
    {
        if (HurtList.Num() >= 14)
        {
            // One that leans on what it has hit would be seen to jump back.
            const auto Worth = [](const FHurt& Each) { return Each.Age - (Each.Pressed > 1.f || Each.bKept ? 1.e4f : 0.f); };
            int32 Oldest = 0;
            for (int32 I = 1; I < HurtList.Num(); ++I) if (Worth(HurtList[I]) > Worth(HurtList[Oldest])) Oldest = I;
            Drop(Oldest);
        }
        H = &HurtList.AddDefaulted_GetRef();
        H->Was = Car->GetActorLocation();
    }
    H->Car = Car; H->Model = Model; H->Size = Size;
    return H;
}

UPalmCrashFx::FMarked& UPalmCrashFx::Mark(APalmVehicle& Car)
{
    if (FMarked* Known = MarkedList.FindByPredicate([&Car](const FMarked& Each) { return Each.Car.Get() == &Car; })) return *Known;
    if (MarkedList.Num() >= 80) MarkedList.RemoveAt(0);
    FMarked& M = MarkedList.AddDefaulted_GetRef();
    M.Car = &Car; M.At = Car.GetActorLocation();
    return M;
}

void UPalmCrashFx::FMarked::Clean() const
{
    for (const FCoat& Coat : Coats)
        if (UMaterialInstanceDynamic* Skin = Coat.Skin.Get())
        {
            Skin->SetVectorParameterValue(TEXT("Car Paint Color"), Coat.Paint);
            if (Coat.bBand) Skin->SetVectorParameterValue(TEXT("Band Color"), Coat.Band);
            for (int32 K = 0; K < 5; ++K) Skin->SetScalarParameterValue(DullDials[K], Coat.Dull[K]);
        }
}

void UPalmCrashFx::Watch()
{
    const double Now = GetWorld()->GetTimeSeconds();
    if (Now - Watched < 1.) return;
    const double Far = 8000. * (Now - Watched);         // further than any of them can drive in that time
    Watched = Now;
    for (int32 I = MarkedList.Num() - 1; I >= 0; --I)
    {
        FMarked& M = MarkedList[I];
        APalmVehicle* Car = M.Car.Get();
        if (!Car) { MarkedList.RemoveAtSwap(I); continue; }
        const FVector Was = M.At;
        M.At = Car->GetActorLocation();
        if (FVector::DistSquared2D(M.At, Was) < FMath::Square(Far) || !UPalmCarWreck::Mend(*Car)) continue;
        M.Clean();
        if (const int32 K = HurtList.IndexOfByPredicate([Car](const FHurt& Each) { return Each.Car.Get() == Car; }); K != INDEX_NONE) Drop(K);
        UE_LOG(LogTemp, Display, TEXT("PALM_CRASH_FX mended car=%s jump_m=%.0f coats=%d"), *Car->GetName(), FVector::Dist2D(M.At, Was) / 100., M.Coats.Num());
        MarkedList.RemoveAtSwap(I);
    }
}

void UPalmCrashFx::Char(APalmVehicle& Car, UStaticMeshComponent& Piece, float Burnt)
{
    FMarked& M = Mark(Car);
    for (int32 Slot = 0; Slot < Piece.GetNumMaterials(); ++Slot)
    {
        auto* Skin = Cast<UMaterialInstanceDynamic>(Piece.GetMaterial(Slot));
        FLinearColor Paint;
        if (!Skin || !Skin->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Car Paint Color")), Paint)) continue;
        FCoat* Coat = M.Coats.FindByPredicate([Skin](const FCoat& Each) { return Each.Skin.Get() == Skin; });
        if (!Coat)
        {
            Coat = &M.Coats.AddDefaulted_GetRef();
            Coat->Skin = Skin; Coat->Paint = Paint;
            Coat->bBand = Skin->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Band Color")), Coat->Band);
            for (int32 K = 0; K < 5; ++K) Skin->GetScalarParameterValue(FHashedMaterialParameterInfo(DullDials[K]), Coat->Dull[K]);
        }
        Coat->Burnt = FMath::Max(Coat->Burnt, Burnt);       // the worst of all that burnt it: a second blast from farther off does not give it its shine back
        const auto Black = [Coat](const FLinearColor& Clean) { return FMath::Lerp(Clean, FLinearColor(.017f, .015f, .014f, Clean.A), Coat->Burnt); };
        Skin->SetVectorParameterValue(TEXT("Car Paint Color"), Black(Coat->Paint));
        if (Coat->bBand) Skin->SetVectorParameterValue(TEXT("Band Color"), Black(Coat->Band));
        for (int32 K = 0; K < 5; ++K) Skin->SetScalarParameterValue(DullDials[K], FMath::Lerp(Coat->Dull[K], DullBurnt[K], Coat->Burnt));
    }
}

float UPalmCrashFx::Soot(const UMaterialInterface* Skin, FLinearColor& Paint, float& Metal) const
{
    for (const FMarked& M : MarkedList)
        for (const FCoat& Coat : M.Coats)
            if (Skin && Coat.Skin.Get() == Skin) { Paint = Coat.Paint; Metal = Coat.Dull[0]; return Coat.Burnt; }
    return 0.f;
}

void UPalmCrashFx::Hurt(APalmVehicle& Hurts, USceneComponent* Model, const FVector& Size, float Nose, float Engine, bool bEngineBehind)
{
    Mark(Hurts);
    if (FMath::Max(Nose, Engine) < .24f) return;
    AActor* const Car = &Hurts;
    FHurt* H = Of(Car, Model, Size);
    if (!H) return;
    if (Nose > H->Nose + .01f || Engine > H->Engine + .01f)
    {
        H->Age = 0.f;
        UE_LOG(LogTemp, Display, TEXT("PALM_CRASH_FX hurt car=%s nose=%.2f engine=%.2f steam=%d smoke=%d"), *Car->GetName(), Nose, Engine, Nose > .27f ? 1 : 0, Engine > .62f ? 1 : 0);
    }
    H->Nose = Nose; H->Engine = Engine; H->bEngineBehind = bEngineBehind;
}

void UPalmCrashFx::Blasted(AActor* Car, USceneComponent* Model, const FVector& Size, const FVector& From, float Share, const FLinearColor& Paint, bool bEmpty)
{
    FHurt* H = Of(Car, Model, Size);
    if (!H) return;
    const FVector Middle = Model->GetComponentTransform().TransformPosition(FVector(0., 0., .5 * Size.Z));
    const FVector Away = (Middle - From).GetSafeNormal2D();
    // Not from under somebody who has one foot in it: everything else of the blast it gets all the same.
    const bool bThrown = !Boards(*H);
    if (bThrown) H->HopV = FMath::Max(H->HopV, 60.f + 240.f * Share);
    const FVector Local = Model->GetComponentTransform().InverseTransformVectorNoScale(Away).GetSafeNormal2D();
    if (bThrown) H->TipAbout = FVector::CrossProduct(FVector::UpVector, Local.IsNearlyZero() ? FVector::RightVector : Local);
    if (bThrown) H->TipV = FMath::Max(H->TipV, 20.f + 88.f * Share);
    if (Share > .8f && bEmpty) H->Burn = FMath::Max(H->Burn, 20.f + 10.f * Share);
    H->Age = 0.f;

    FThrow Hit;
    Hit.At = Middle - Away * (.42 * Size.Y); Hit.Normal = -Away; Hit.Motion = Away * 300.; Hit.Closing = 700.f + 1100.f * Share; Hit.Wall = float(.5 * Size.Y);
    GroundRound(Middle, Hit.Ground);
    const float Close = Near(Middle);
    const auto Some = [Close](float Value) { return FMath::RoundToInt32(Value * Close); };
    Throw(Pools[Glass], Hit, Some(20.f + 140.f * Share), .42f, 1.1f, 420.f, 430.f, FVector(.8, 1.2, 1.1));
    Throw(Pools[Plastic], Hit, Some(2.f + 14.f * Share), .4f, 1.2f, 470.f, 560.f, FVector(1., 1., 1.));
    Throw(Pools[Steel], Hit, Some(2.f + 17.f * Share), .5f, 1.4f, 560.f, 620.f, FVector(1.2, .6, .6));
    if (FPool* Pool = PaintPool(Paint)) Throw(*Pool, Hit, Some(6.f + 28.f * Share), .3f, 1.2f, 430.f, 520.f, FVector(1., 1., 1.));
    const float Floor = Hit.Ground.Num() ? float(Hit.Ground[0].Z) : float(Middle.Z - 70.);
    Sparks(Hit.At, (-Away * .4 + FVector(0., 0., .9)).GetSafeNormal(), 380.f, 520.f, Some(20.f + 100.f * Share), Floor);
    UE_LOG(LogTemp, Display, TEXT("PALM_CRASH_FX blasted car=%s share=%.2f burn=%.0f hop=%.0f near=%.2f"), *Car->GetName(), Share, H->Burn, H->HopV, Close);
}

void UPalmCrashFx::MoveChips(float Dt)
{
    const double Now = GetWorld()->GetTimeSeconds();
    const bool bSweep = Now - Swept > 1.;
    if (bSweep) Swept = Now;
    const auto* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0);
    const FVector Eye = Cam ? Cam->GetCameraLocation() : FVector::ZeroVector;
    // The car that crumbs are over or lie on. They come in a row, so it is looked up once for all of them.
    struct { const APalmVehicle* Car = nullptr; FTransform Model; FVector V = FVector::ZeroVector; } Ride;
    const auto Over = [&Ride](const FChip& C)
    {
        const APalmVehicle* const Car = C.On.Get();
        if (!Car || Car == Ride.Car) return Car != nullptr;
        const USceneComponent* const Model = Car->IsHidden() ? nullptr : UPalmCarWreck::MetalOf(*Car).Model;
        if (!Model) return false;
        Ride.Car = Car; Ride.Model = Model->GetComponentTransform(); Ride.V = Car->GetActorForwardVector() * double(Car->GetSignedSpeed());
        return true;
    };
    for (FPool& Pool : Pools)
    {
        UInstancedStaticMeshComponent* Part = Pool.Part.Get();
        if (!Part || (Pool.Flying == 0 && Pool.Riding == 0 && !Pool.bStale && !bSweep)) continue;
        bool bDraw = Pool.Flying > 0 || Pool.bStale;
        Pool.Flying = Pool.Riding = 0;
        int32 There = 0;
        for (int32 I = 0; I < Pool.Chips.Num(); ++I)
        {
            FChip& C = Pool.Chips[I];
            if (C.State == 0) continue;
            ++There;
            if (C.State == 2)
            {
                // What lies there stays for a good while, and goes when he is far from it.
                if (!bSweep || Now - C.Born < 60. || FVector::DistSquared(C.X, Eye) < FMath::Square(Now - C.Born > 240. ? 2500. : 5500.)) continue;
                C.State = 0; --There;
                Pool.Places[I].SetScale3D(FVector(.001));
                bDraw = true;
                continue;
            }
            if (C.State == 3)
            {
                const bool bThere = Over(C);
                const FTransform To = bThere ? C.Lain * Ride.Model : FTransform(C.Q, C.X);
                const double Step = FVector::DistSquared(To.GetLocation(), C.X);
                if (!bThere || Step > FMath::Square(400.) || (bSweep && FVector::DistSquared(C.X, Eye) > FMath::Square(7000.)))
                {
                    C.State = 0; --There;           // mended, taken elsewhere, or nobody sees it
                    Pool.Places[I].SetScale3D(FVector(.001));
                    bDraw = true;
                    continue;
                }
                const FVector Was = C.V;
                C.V = Ride.V;
                if (Step > 1.e-3) { C.X = To.GetLocation(); C.Q = To.GetRotation(); Pool.Places[I] = FTransform(C.Q, C.X, C.Scale); bDraw = true; }
                if ((Ride.V - Was).Size() < C.Hold * FMath::Max(Dt, .004f) && Ride.V.Size() < 1.6 * C.Hold) { ++Pool.Riding; continue; }
                // The car goes away from under it, or stops and it goes on.
                C.State = 1; C.Bounced = 0;
                C.V = (Was.SizeSquared() > Ride.V.SizeSquared() ? Was : Ride.V) * Rng.FRandRange(.7f, .92f) + FVector(Rng.VRand()) * 35. + FVector(0., 0., Rng.FRandRange(30.f, 110.f));
                C.Spin = Rng.FRandRange(-14.f, 14.f);
                C.Floor = float(Ride.Model.GetLocation().Z);
            }
            C.V.Z -= 980. * Dt;
            C.V *= double(FMath::Exp(-C.Drag * Dt));
            if (C.Drag > 2.f)           // a leaf swings on its way down
            {
                const double Beat = 5. * (Now - C.Born) + I;
                C.V += FVector(FMath::Sin(Beat), FMath::Cos(1.3 * Beat), 0.) * (430. * Dt);
            }
            C.X += C.V * Dt;
            if (C.Wall > 0.f)
            {
                const FVector From = C.X - C.Face;
                const double Depth = FVector::DotProduct(From, C.Out);
                if (Depth < 0. && Depth > -70. && FVector::VectorPlaneProject(From, C.Out).Size2D() < C.Wall)
                {
                    C.X -= C.Out * Depth;
                    if (const double In = FVector::DotProduct(C.V, C.Out); In < 0.) C.V -= C.Out * (In * 1.3);
                }
            }
            C.Q = (FQuat(C.Axis, C.Spin * Dt) * C.Q).GetNormalized();
            const auto Lay = [this, &Pool, &C]          // it falls over onto its flat side
            {
                const FVector Thin = C.Q.RotateVector(Pool.Thin);
                C.Q = (FQuat::FindBetweenNormals(Thin, (FVector(0., 0., Thin.Z < 0. ? -1. : 1.) + FVector(Rng.VRand()) * .06).GetSafeNormal()) * C.Q).GetNormalized();
            };
            if (C.On.IsValid() && Over(C))
            {
                const FVector L = Ride.Model.InverseTransformPosition(C.X);
                float Top = -1.f;
                if (FMath::Abs(L.X) > 300. || FMath::Abs(L.Y) > 112. || L.Z < 20.) C.On = nullptr;          // past it
                else if (C.V.Z < 0. && UPalmDents::Top(*Ride.Car, float(L.X), float(L.Y), Top) && L.Z < Top + 1.2 && L.Z > Top - 15.)
                {
                    const FVector Rel = C.V - Ride.V;
                    C.X.Z += Top + 1.2 - L.Z;
                    C.V = Ride.V + FVector(Rel.X * .55, Rel.Y * .55, -Rel.Z * Pool.Bounce * Rng.FRandRange(.6f, 1.2f));
                    C.Axis = (C.Axis + FVector(Rng.VRand()) * .8).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
                    C.Spin *= .55f;
                    if (++C.Bounced > 3 || Rel.Z > -70.)
                    {
                        Lay();
                        C.State = 3;
                        C.X.Z -= .7;
                        C.V = Ride.V;
                        C.Lain = FTransform(C.Q, C.X) * Ride.Model.Inverse();
                        C.Hold = Rng.FRandRange(260.f, 900.f);
                        ++Pool.Riding;
                        Pool.Places[I] = FTransform(C.Q, C.X, C.Scale);
                        bDraw = true;
                        continue;
                    }
                }
            }
            const double Lies = C.Floor + Pool.HalfThick * C.Scale.Z;
            if (C.X.Z < Lies + .6 && C.V.Z < 0.)
            {
                C.X.Z = Lies + .6;
                const float Give = Pool.Bounce * Rng.FRandRange(.6f, 1.2f);
                C.V = FVector(C.V.X * Pool.Grip, C.V.Y * Pool.Grip, -C.V.Z * Give);
                C.Axis = (C.Axis + FVector(Rng.VRand()) * .8).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
                C.Spin *= .55f;
                ++C.Bounced;
                if (C.V.Z < 42. || C.Bounced > 4)
                {
                    C.State = 2;
                    Lay();
                    C.X.Z = Lies;
                }
            }
            else if (C.X.Z < C.Floor - 400.) { C.State = 0; --There; }
            Pool.Flying += C.State == 1;
            // Right before the lens a piece as big as a hand covers half of the picture.
            const double Lens = C.State == 1 ? FMath::Clamp((FVector::Dist(C.X, Eye) - 60. - 25. * C.Scale.GetMax()) / 90., .001, 1.) : 1.;
            Pool.Places[I] = C.State == 0 ? ChipHidden(C.X) : FTransform(C.Q, C.X, C.Scale * Lens);
        }
        Pool.bStale = false;
        if (!bDraw) continue;
        // Cards that show nothing wait beside one that does, so that the bounds of the whole stay small.
        FVector Beside = Eye;
        for (int32 I = 0; I < Pool.Chips.Num(); ++I) if (Pool.Chips[I].State != 0) { Beside = Pool.Chips[I].X; break; }
        for (int32 I = 0; I < Pool.Chips.Num(); ++I) if (Pool.Chips[I].State == 0) Pool.Places[I] = ChipHidden(Beside);
        Part->BatchUpdateInstancesTransforms(0, Pool.Places, true, false, true);       // the places go to the renderer by themselves, and the bounds with them
        if ((There > 0) != Part->GetVisibleFlag()) Part->SetVisibility(There > 0);
    }
}

void UPalmCrashFx::MoveSparks(float Dt)
{
    UInstancedStaticMeshComponent *HotPart = Hot.Get(), *CoolPart = Cool.Get(), *DyingPart = Dying.Get();
    if (!HotPart || !CoolPart || !DyingPart || (Fires.Num() == 0 && Streaks.IsEmpty() && HotShown + CoolShown + DyingShown == 0)) return;
    const bool bAirs = UPalmDents::In(this) != nullptr;
    if (Fires.Num() || !Streaks.IsEmpty())
    {
        // The city by the beach is lit in small numbers, the other maps as bright as the world is.
        const UPalmBlastFx* Blast = GetWorld()->GetSubsystem<UPalmBlastFx>();
        const float Glow = UPalmBlastFx::Candelas(260.f, 1.f, Blast ? Blast->DayShare() : .05f);
        if (!FMath::IsNearlyEqual(Glow, GlowOf, .05f * Glow))
        {
            GlowOf = Glow;
            if (auto* Skin = Cast<UMaterialInstanceDynamic>(HotPart->GetMaterial(0))) Skin->SetVectorParameterValue(TEXT("Glow"), FLinearColor(64.f, 34.f, 11.f) * Glow);
            if (auto* Skin = Cast<UMaterialInstanceDynamic>(CoolPart->GetMaterial(0))) Skin->SetVectorParameterValue(TEXT("Glow"), FLinearColor(24.f, 7.2f, 1.1f) * Glow);
            if (auto* Skin = Cast<UMaterialInstanceDynamic>(DyingPart->GetMaterial(0))) Skin->SetVectorParameterValue(TEXT("Glow"), FLinearColor(2.6f, .42f, .05f) * Glow);
        }
    }
    const auto* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0);
    const FVector Eye = Cam ? Cam->GetCameraLocation() : FVector::ZeroVector;
    const double Pixel = 2. * FMath::Tan(FMath::DegreesToRadians(.5 * (Cam ? Cam->GetFOVAngle() : 80.))) / 1920.;
    TArray<FTransform> Shows[3];
    // A short moving reflection, clipped at both ends of the real shot.
    // One to three rendered frames. No second actor or line through walls.
    for (int32 I = Streaks.Num() - 1; I >= 0; --I)
    {
        FStreak& Z = Streaks[I];
        const float Duration = FMath::Clamp(Z.Distance / 35600.f, .026f, .065f);
        const float Phase = FMath::Clamp((Z.Age + .008f) / Duration, 0.f, 1.f);
        const float Front = FMath::Lerp(122.f, Z.Distance, Phase);
        const float Tail = FMath::Max(66.f, Front - FMath::Min(244.f, Z.Distance * .29f));
        const FVector Mid = Z.From + Z.Way * (.5 * (Front + Tail));
        const double Away = FVector::Dist(Mid, Eye);
        if (Away > 108. && Front > Tail && Away < 6300.)
        {
            const double Thin = FMath::Clamp(Away * Pixel * 1.19, .46, 2.6);
            Shows[1].Emplace(Z.Way.ToOrientationQuat(), Mid, FVector(Front - Tail, Thin, Thin) / 100.);
        }
        Z.Age += Dt;
        if (Z.Age >= Duration) Streaks.RemoveAtSwap(I, EAllowShrinking::No);
    }
    for (int32 I = Fires.Num() - 1; I >= 0; --I)
    {
        FSpark& S = Fires[I];
        S.Life -= Dt;
        if (S.Life <= 0.f) { Fires.RemoveAtSwap(I, EAllowShrinking::No); continue; }
        S.V.Z -= 980. * Dt;
        // So small a thing is soon stopped by the air. One that flew on for metres, as bright as at first, came close to a film camera, and out of its focus it was a glowing block as big as a hand.
        S.V *= double(FMath::Exp((bAirs && S.Wide <= 1.f ? -2.6f : -.9f) * Dt));
        S.X += S.V * Dt;
        if (S.X.Z < S.Floor + .4 && S.V.Z < 0.)
        {
            if (S.bBounced) { S.Life = FMath::Min(S.Life, .06f); S.V.Z = 0.; }
            else S.V = FVector(S.V.X * .6, S.V.Y * .6, -S.V.Z * .42);
            S.X.Z = S.Floor + .4;
            S.bBounced = true;
        }
        // The path of a thirtieth of a second. The game is drawn at about half of the width of the screen, and what is thinner than one of those dots comes out as a dotted line.
        const double Away = FVector::Dist(S.X, Eye), Long = FMath::Clamp(S.V.Size() * .034, 2., 34. * S.Wide);
        const double Thin = FMath::Max(.35, Away * Pixel * 1.9) * S.Wide * (.55 + .45 * FMath::Min(1.f, S.Life * 4.f));
        TArray<FTransform>& Show = Shows[S.Life > .5f * S.Full ? 0 : bAirs && S.Life < .24f * S.Full ? 2 : 1];          // white, orange, a dull red, gone
        if (Show.Num() < SparkRoom) Show.Emplace(S.V.IsNearlyZero() ? FQuat::Identity : S.V.ToOrientationQuat(), S.X, FVector(Long, Thin, Thin) / 100.);
    }
    for (int32 K = 0; K < 3; ++K)
    {
        UInstancedStaticMeshComponent* Part = K == 0 ? HotPart : K == 1 ? CoolPart : DyingPart;
        int32& Shown = K == 0 ? HotShown : K == 1 ? CoolShown : DyingShown;
        TArray<FTransform>& Show = Shows[K];
        const int32 Live = Show.Num(), Touched = FMath::Max(Live, Shown);
        if (Touched == 0) continue;
        while (Show.Num() < Touched) Show.Add(ChipHidden(Live ? Show[0].GetLocation() : Eye));
        Part->BatchUpdateInstancesTransforms(0, Show, true, false, true);
        if ((Live > 0) != (Shown > 0)) Part->SetVisibility(Live > 0);
        Shown = Live;
    }
}

void UPalmCrashFx::FSlide::Hush()
{
    for (const TWeakObjectPtr<UAudioComponent>& Voice : Voices) if (Voice.IsValid()) Voice->FadeOut(.09f, 0.f);         // and then it is gone: see bAutoDestroy
}

bool UPalmCrashFx::Flank(FSlide& S, float Dt)
{
    S.Rubs.Reset();
    APalmVehicle* const Car = S.Model.IsValid() ? Cast<APalmVehicle>(S.Model->GetOwner()) : nullptr;
    UPalmDents* const Dents = Car && Dt > 0.f ? UPalmDents::In(this) : nullptr;
    if (!Dents) return false;
    const FVector Here = Car->GetActorLocation(), Pace = S.Was.IsZero() ? S.Along : (Here - S.Was) / Dt, Along = FVector::VectorPlaneProject(Pace, S.Normal);
    S.Was = Here;
    const FTransform Frame(Car->GetActorQuat(), FVector(Here.X, Here.Y, S.Model->GetComponentLocation().Z));
    const FVector Out = Frame.InverseTransformVectorNoScale(-S.Normal).GetSafeNormal2D();
    if (FMath::Abs(Out.Y) < .86 || Along.SizeSquared() < FMath::Square(150.) || Along.SizeSquared() > FMath::Square(8000.)) return false;
    const FPalmCarMetal Metal = UPalmCarWreck::MetalOf(*Car);
    if (!Metal.Hull || UPalmCarWreck::Reshaped(*Car)) return false;
    constexpr int32 Looks = 8;
    constexpr double Inside = 30., Reach = 15.;
    const double Side = Out.Y > 0. ? 1. : -1., Half = .5 * Metal.Size.Y, High = .41 * Metal.Size.Z;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmFlank), false, Car);
    if (Car->GetDriverCharacter()) Query.AddIgnoredActor(Car->GetDriverCharacter());
    const FCollisionResponseParams Answers(Metal.Hull->GetCollisionResponseToChannels());
    FHitResult Met[Looks];
    double Gaps[Looks], Least = 1.e6;
    const auto Place = [&Metal](int32 I) { return Metal.Size.X * (.44 - .88 * I / (Looks - 1)); };
    for (int32 I = 0; I < Looks; ++I)
    {
        Gaps[I] = 1.e6;
        const FVector From = Frame.TransformPosition(FVector(Place(I), Side * (Half - Inside), High)), To = Frame.TransformPosition(FVector(Place(I), Side * (Half + Reach), High));
        if (!GetWorld()->LineTraceSingleByChannel(Met[I], From, To, Metal.Hull->GetCollisionObjectType(), Query, Answers) || Met[I].bStartPenetrating || FVector::DotProduct(Met[I].ImpactNormal, S.Normal) < .8) continue;
        Gaps[I] = Met[I].Distance - Inside;
        Least = FMath::Min(Least, Gaps[I]);
    }
    if (Least > Reach) return false;
    // What a flank gives, and how it bulges, is as much as this.
    int32 First = INDEX_NONE, Last = INDEX_NONE;
    for (int32 I = 0; I < Looks; ++I)
        if (Gaps[I] < Least + 4.5)
        {
            if (First == INDEX_NONE) First = I;
            Last = I;
            S.Rubs.Add(Met[I].ImpactPoint);
        }
    // Side by side with another car that is as fast nothing rubs.
    const APalmVehicle* const Other = Cast<APalmVehicle>(Met[First].GetActor());
    const FVector Slip = Other ? Along - FVector::VectorPlaneProject(Other->GetActorForwardVector() * Other->GetSignedSpeed(), S.Normal) : Along;
    if (Slip.SizeSquared() < FMath::Square(150.)) { S.Rubs.Reset(); return false; }
    ++S.Frames;
    S.Away = float(Least);
    S.Along = Slip;
    S.Local = S.Model->GetComponentTransform().InverseTransformPosition(Met[First].ImpactPoint);
    // It leans over to what it rubs on: there is no daylight between them, or nobody would believe the sparks.
    if (FHurt* const H = Folds() ? Of(Car, S.Model.Get(), Metal.Size) : nullptr; H && (H->Deep <= .1f || FMath::Abs(H->PressWay.Y) > .8))
    {
        Turn(*H, FVector(0., Side, 0.), FMath::Clamp(float(Least), .2f, 14.f)); H->PressAt = Here;
        H->Deep = FMath::Clamp(float(Least), .2f, 14.f);
    }
    Dents->Rub(*Car, Side > 0. ? 3 : 2, float(Place(Last)) - 16.f, float(Place(First)) + 16.f, float(Slip.Size()));
    if (!Other && FVector::DistSquared(S.Marked, Met[First].ImpactPoint) > FMath::Square(52.))
    {
        S.Marked = Met[First].ImpactPoint;
        // What stops a car is not always where one sees the wall: the mark goes on what is drawn.
        FHitResult Drawn;
        Query.bTraceComplex = true;
        const bool bDrawn = GetWorld()->LineTraceSingleByChannel(Drawn, S.Marked + S.Normal * 25., S.Marked - S.Normal * 12., Metal.Hull->GetCollisionObjectType(), Query, Answers) && !Drawn.bStartPenetrating && FVector::DotProduct(Drawn.ImpactNormal, S.Normal) > .7;
        Scuff(bDrawn ? Drawn : Met[First], Along, S.Paint);
    }
    return true;
}

// Its paint and the dirt of its flank, wiped along the wall in lines. A sheet a little before the wall darkens what is behind it: that is right by day and by night.
void UPalmCrashFx::Scuff(const FHitResult& On, const FVector& Along, const FLinearColor& Paint)
{
    AActor* const Holder = Pools[Glass].Part.IsValid() ? Pools[Glass].Part->GetOwner() : nullptr;
    if (!Smear || !Sheet || !Holder || Near(On.ImpactPoint) <= .02f) return;
    FScuffInk* Ink = ScuffInks.FindByPredicate([&Paint](const FScuffInk& Each) { return Each.Skin.IsValid() && FVector3f(Each.Paint.R - Paint.R, Each.Paint.G - Paint.G, Each.Paint.B - Paint.B).SizeSquared() < .004f; });
    if (!Ink && ScuffInks.Num() >= 6) Ink = &ScuffInks[Rng.RandHelper(ScuffInks.Num())];
    if (!Ink)
    {
        constexpr int32 Wide = 256, High = 48;
        const float Most = FMath::Max3(Paint.R, Paint.G, Paint.B);
        const FLinearColor Dirt(.25f, .23f, .22f), Own = Most > .02f ? Paint * (.6f / Most) : Dirt, Dark = FMath::Lerp(Dirt, Own, .55f);
        TArray<TArray<FColor>> Mips;
        TArray<FLinearColor> Dots;
        Dots.SetNumUninitialized(Wide * High);
        for (int32 Y = 0; Y < High; ++Y)
            for (int32 X = 0; X < Wide; ++X)
            {
                const float U = (X + .5f) / Wide, V = FMath::Abs((Y + .5f) / High * 2.f - 1.f), Edge = 1.f - FMath::SmoothStep(.5f, 1.f, V), Ends = FMath::SmoothStep(0.f, .24f, U) * FMath::SmoothStep(0.f, .24f, 1.f - U);
                const float Lines = .7f * PalmDentShape::Noise(X / 90.f, Y / 2.6f, 5.f) + .5f * PalmDentShape::Noise(X / 34.f, Y / 1.6f, 9.f) + .5f * Edge - .16f;
                Dots[Y * Wide + X] = FMath::Lerp(FLinearColor::White, Dark, .92f * FMath::SmoothStep(-.05f, .5f, Lines) * Edge * Ends);
            }
        for (int32 W = Wide, H = High; ; W /= 2, H /= 2)
        {
            TArray<FColor>& Mip = Mips.AddDefaulted_GetRef();
            Mip.Reserve(W * H);
            for (const FLinearColor& Each : Dots) Mip.Add(Each.ToFColor(true));
            if (H <= 3) break;
            TArray<FLinearColor> Half;
            Half.Reserve(W * H / 4);
            for (int32 Y = 0; Y + 1 < H; Y += 2) for (int32 X = 0; X + 1 < W; X += 2) Half.Add((Dots[Y * W + X] + Dots[Y * W + X + 1] + Dots[(Y + 1) * W + X] + Dots[(Y + 1) * W + X + 1]) * .25f);
            Dots = MoveTemp(Half);
        }
        UTexture2D* const Picture = FPalmPaper::Texture(FIntPoint(Wide, High), Mips, true);
        UMaterialInstanceDynamic* const Skin = Picture ? UMaterialInstanceDynamic::Create(Smear, this) : nullptr;
        if (!Skin) return;
        Skin->SetTextureParameterValue(TEXT("Stains"), Picture);
        Kept.Add(Picture); Kept.Add(Skin);
        Ink = &ScuffInks.Add_GetRef({ Paint, Skin });
    }
    constexpr int32 Room = 40;
    if (Scuffs.Num() < Room) Scuffs.AddDefaulted();
    TWeakObjectPtr<UStaticMeshComponent>& Slot = Scuffs[ScuffNext % Scuffs.Num()];
    ScuffNext = (ScuffNext + 1) % Room;
    UStaticMeshComponent* Part = Slot.Get();
    if (!Part)
    {
        Part = NewObject<UStaticMeshComponent>(Holder, NAME_None, RF_Transient);
        Holder->AddInstanceComponent(Part);
        Part->SetupAttachment(Holder->GetRootComponent());
        Part->SetMobility(EComponentMobility::Movable);
        Part->SetStaticMesh(Sheet);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetCanEverAffectNavigation(false);
        Part->SetCastShadow(false);
        Part->SetCullDistance(5000.f);
        Part->SetMaterial(0, Ink->Skin.Get());
        Part->RegisterComponent();
        Slot = Part;
    }
    else Part->SetMaterial(0, Ink->Skin.Get());
    const FVector Way = FVector::VectorPlaneProject(Along, On.ImpactNormal).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
    const FQuat Turn = FRotationMatrix::MakeFromZX(On.ImpactNormal, Rng.FRand() < .5f ? Way : -Way).ToQuat();
    Part->SetWorldTransform(FTransform(Turn, On.ImpactPoint + On.ImpactNormal * 1. + FVector(0., 0., Rng.FRandRange(-1.5f, 1.5f)), FVector(.74, Rng.FRandRange(.15f, .21f), 1.)));
}

void UPalmCrashFx::Slides(float Dt)
{
    const double Now = GetWorld()->GetTimeSeconds();
    for (int32 I = SlideList.Num() - 1; I >= 0; --I)
    {
        FSlide& S = SlideList[I];
        const USceneComponent* Model = S.Model.Get();
        if (Model && !S.bDrag && Flank(S, Dt)) S.Until = FMath::Max(S.Until, Now + .1);
        if (!Model || Now > S.Until)
        {
            if (S.Frames > 0) UE_LOG(LogTemp, Display, TEXT("PALM_CRASH scrape ends flank_frames=%d last_gap_cm=%.0f marks=%d frame=%llu"), S.Frames, S.Away, Scuffs.Num(), (unsigned long long)GFrameCounter);
            S.Hush(); SlideList.RemoveAtSwap(I);
            continue;
        }
        const FVector At = Model->GetComponentTransform().TransformPosition(S.Local);
        const float Close = Near(At), Pace = float(S.Along.Size());
        // Metal on stone, for as long as it goes on and as loud as it is fast. Two voices of one recording, one lower and half of it ahead: so nobody hears where it begins again.
        for (int32 K = 0; K < 2 && UPalmImpactFeedback::Layered(this); ++K)
        {
            const float Loud = FMath::Clamp(Pace / 1500.f, .1f, .75f) * (K == 0 ? 1.f : .7f) * (S.bDrag ? .4f : 1.f), High = (K == 0 ? .8f : 1.02f) + .2f * FMath::Clamp(Pace / 1800.f, 0.f, 1.f) + (S.bDrag ? .22f : 0.f);
            UAudioComponent* Voice = S.Voices[K].Get();
            if (!Voice)
            {
                Voice = UPalmSound::Loop(S.Model.Get(), TEXT("car_scrape"));
                if (!Voice) break;
                S.Voices[K] = Voice;
                Voice->bAutoDestroy = true;
                Voice->SetRelativeLocation(S.Local);
                Voice->SetPitchMultiplier(High);
                Voice->SetVolumeMultiplier(Loud);
                Voice->FadeIn(.03f, 1.f, Rng.FRandRange(0.f, .5f) + .55f * K);          // not the same scrape each time
                if (K == 0) UE_LOG(LogTemp, Display, TEXT("PALM_CRASH %s begins kmh=%.0f frame=%llu"), S.bDrag ? TEXT("drag") : TEXT("scrape"), Pace * .036f, (unsigned long long)GFrameCounter);
                continue;
            }
            Voice->SetRelativeLocation(S.Local);
            Voice->SetPitchMultiplier(High);
            Voice->SetVolumeMultiplier(Loud);
        }
        if (Close <= .02f) continue;
        if (S.bDrag)
        {
            // It hops along: showers with gaps between them.
            const double Beat = Now * 9. + S.Local.Y;
            S.Due += FMath::Sin(Beat) + FMath::Sin(2.3 * Beat) > -.2 ? Dt * FMath::Clamp(Pace * .07f, 14.f, 90.f) * Close : 0.f;
            const int32 Few = FMath::FloorToInt32(S.Due);
            S.Due -= Few;
            Sparks(At, S.Along / FMath::Max(1.f, Pace), .45f * Pace, 70.f + .06f * Pace, Few, float(Model->GetComponentLocation().Z));
            continue;
        }
        const bool bRow = S.Rubs.Num() > 0;
        S.Due += Dt * (bRow ? FMath::Clamp(Pace * .45f, 90.f, 400.f) : FMath::Clamp(Pace * .22f, 60.f, 260.f)) * Close;
        const int32 Many = FMath::FloorToInt32(S.Due);
        S.Due -= Many;
        const float Floor = float(Model->GetComponentLocation().Z);
        // Up out of the gap between the two, for in there nobody sees them.
        const FVector Up = (S.Along / FMath::Max(1.f, Pace) * .5 + S.Normal * .25 + FVector(0., 0., .55)).GetSafeNormal();
        if (!bRow) Sparks(At, Up, .6f * Pace + 120.f, 240.f + .2f * Pace, Many, Floor);
        else for (int32 K = 0; K < Many; ++K) Sparks(S.Rubs[Rng.RandHelper(S.Rubs.Num())] + S.Normal * 4., Up, .8f * Pace + 260.f, 260.f + .25f * Pace, 1, Floor);          // the air takes more of their way now
        Glint(At + S.Normal * 35. + FVector(0., 0., 30.), .8f * Close);
        S.Flakes += Dt * FMath::Clamp(Pace * .02f, 5.f, 26.f) * Close;
        if (S.Flakes >= 1.f)
        {
            FThrow From;
            From.At = At; From.Normal = S.Normal; From.Motion = S.Along * .8; From.Closing = 260.f; From.Wall = 200.f;
            From.Ground.Add(FVector(At.X, At.Y, Floor));
            if (FPool* Paint = PaintPool(S.Paint)) Throw(*Paint, From, FMath::FloorToInt32(S.Flakes), .2f, .55f, 150.f, 190.f, FVector(1., 1., 1.));
            S.Flakes = FMath::Frac(S.Flakes);
        }
    }
}

UDecalComponent* UPalmCrashFx::Pool(const FVector& From, float Depth, float Thick, const FLinearColor* Tint)
{
    FHitResult Hit;
    if (!Wet || !GetWorld()->LineTraceSingleByObjectType(Hit, From, From - FVector(0., 0., Depth), FCollisionObjectQueryParams(ECC_WorldStatic)) || Hit.ImpactNormal.Z < .8) return nullptr;
    Puddles.RemoveAll([](const auto& Each) { return !Each.IsValid(); });
    if (Puddles.Num() >= 10) { Puddles[0]->DestroyComponent(); Puddles.RemoveAt(0); }
    UMaterialInstanceDynamic* Skin = UMaterialInstanceDynamic::Create(Wet, this);
    if (Tint) Skin->SetVectorParameterValue(TEXT("Albedo Color"), *Tint);
    const FQuat Into = FQuat(Hit.ImpactNormal, Rng.FRandRange(0.f, 2.f * UE_PI)) * FRotationMatrix::MakeFromX(-Hit.ImpactNormal).ToQuat();
    auto* Decal = UGameplayStatics::SpawnDecalAtLocation(this, Skin, FVector(Thick, 100., 100.), Hit.ImpactPoint, Into.Rotator());
    if (!Decal) return nullptr;
    Decal->SetRelativeScale3D(FVector(1., .1, .1));
    Decal->SetSortOrder(2);
    Decal->SetFadeScreenSize(.004f);
    Puddles.Add(Decal);
    return Decal;
}

bool UPalmCrashFx::IsHydrant(const UPrimitiveComponent* Part)
{
    static const FName Known = []
    {
        for (const FPipeRow& Row : PipeRows)
            if (Row.Role == 5 && Row.Path) return FName(*FPackageName::ObjectPathToPackageName(FString(Row.Path)));
        return FName();
    }();
    const auto* Mesh = Cast<UStaticMeshComponent>(Part);
    return !Known.IsNone() && Mesh && Mesh->GetStaticMesh() && Mesh->GetStaticMesh()->GetPackage()->GetFName() == Known;
}

bool UPalmCrashFx::Shear(const FHitResult& Hit, const FVector& Velocity, float Closing)
{
    // Four bolts hold it, and a car at walking pace does not break them. It is a post, so the slant of the bumper that meets it says little about how hard:
    // the pace counts, unless the car only brushes past.
    const float Pace = float(Velocity.Size2D());
    if (Pace < 560.f || Closing < .3f * Pace || !IsHydrant(Hit.GetComponent()) || Jets.Num() >= 8 || Near(Hit.ImpactPoint) <= .02f) return false;
    const float Knock = FMath::Max(Closing, .85f * Pace);
    auto* Part = CastChecked<UStaticMeshComponent>(Hit.GetComponent());
    auto* Many = Cast<UInstancedStaticMeshComponent>(Part);
    FTransform Home = Part->GetComponentTransform();
    if (Many && !Many->GetInstanceTransform(Hit.Item, Home, true)) return false;
    AActor* Holder = Pools[Glass].Part.IsValid() ? Pools[Glass].Part->GetOwner() : nullptr;
    if (!Holder) return false;

    FJet& J = Jets.AddDefaulted_GetRef();
    J.Stood = Part; J.Home = Home; J.Item = Many ? Hit.Item : INDEX_NONE; J.Collision = uint8(Part->GetCollisionEnabled());
    if (Many) Many->UpdateInstanceTransform(Hit.Item, FTransform(Home.GetRotation(), Home.GetLocation() - FVector(0., 0., 1500.), FVector(.001)), true, true, true);
    else
    {
        Part->SetVisibility(false);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    }
    auto* Loose = NewObject<UStaticMeshComponent>(Holder, NAME_None, RF_Transient);
    Holder->AddInstanceComponent(Loose);
    Loose->SetMobility(EComponentMobility::Movable);
    Loose->SetStaticMesh(Part->GetStaticMesh());
    for (int32 Slot = 0; Slot < Part->GetNumMaterials(); ++Slot) Loose->SetMaterial(Slot, Part->GetMaterial(Slot));
    Loose->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Loose->SetCanEverAffectNavigation(false);
    Loose->SetWorldTransform(Home);
    Loose->RegisterComponent();
    J.Loose = Loose;

    const FBoxSphereBounds Box = Part->GetStaticMesh()->GetBounds();
    J.Middle = Box.Origin * Home.GetScale3D(); J.Half = Box.BoxExtent * Home.GetScale3D().GetAbs();
    J.Q = Home.GetRotation();
    J.X = Home.GetLocation() + J.Q.RotateVector(J.Middle);
    J.Floor = float(J.X.Z - J.Half.Z);
    J.Pipe = FVector(J.X.X, J.X.Y, J.Floor + 6.);
    const FVector Way = Velocity.GetSafeNormal2D().IsNearlyZero() ? -Hit.ImpactNormal.GetSafeNormal2D() : Velocity.GetSafeNormal2D();
    const FVector Side = FVector::CrossProduct(FVector::UpVector, Way) * (Rng.FRand() < .5f ? -1. : 1.);
    J.V = Way * (FMath::Min(Knock, 2400.f) * .82) + Side * Rng.FRandRange(60.f, 220.f) + FVector(0., 0., 240. + .16 * FMath::Min(Knock, 2400.f));
    J.Axis = (FVector::CrossProduct(FVector::UpVector, Way) + FVector(Rng.VRand()) * .3).GetSafeNormal();
    J.Spin = FMath::Clamp(Knock * .0075f, 6.f, 14.f);
    J.Cloud = 0;

    // Chips of concrete where its foot was.
    FThrow From;
    From.At = J.Pipe; From.Normal = FVector::UpVector; From.Motion = Way * (.3 * Knock); From.Closing = 700.f;
    GroundRound(J.Pipe, From.Ground);
    Throw(Pools[Steel], From, 14, .4f, 1.4f, 260.f, 330.f, FVector(1.1, .8, .8));
    Sparks(Hit.ImpactPoint, (Way + FVector(0., 0., .5)).GetSafeNormal(), .5f * Knock, 260.f, 40, J.Floor);
    Glint(Hit.ImpactPoint + FVector(0., 0., 40.), .8f);
    UE_LOG(LogTemp, Display, TEXT("PALM_CRASH_FX hydrant at=%s kmh=%.0f instanced=%d down=%d"), *J.Pipe.ToCompactString(), Pace * .036f, Many ? 1 : 0, Jets.Num());
    return true;
}

void UPalmCrashFx::StandUp(int32 Index)
{
    FJet& J = Jets[Index];
    if (UStaticMeshComponent* Part = J.Stood.Get())
    {
        if (auto* Many = Cast<UInstancedStaticMeshComponent>(Part)) Many->UpdateInstanceTransform(J.Item, J.Home, true, true, true);
        else
        {
            Part->SetVisibility(true);
            Part->SetCollisionEnabled(ECollisionEnabled::Type(J.Collision));
        }
    }
    if (J.Loose.IsValid()) J.Loose->DestroyComponent();
    if (J.Puddle.IsValid()) J.Puddle->DestroyComponent();
    Jets.RemoveAt(Index);
}

void UPalmCrashFx::Fly(FJet& J, float Dt)
{
    UStaticMeshComponent* Loose = J.Loose.Get();
    if (!Loose) return;
    if (J.bLies)
    {
        if (J.Q.Equals(J.Rests, .0005)) return;
        J.Q = FQuat::Slerp(J.Q, J.Rests, 1. - FMath::Exp(-11. * Dt)).GetNormalized();
        if (J.Q.AngularDistance(J.Rests) < .01) J.Q = J.Rests;
    }
    else
    {
        J.V.Z -= 980. * Dt;
        const FVector Next = J.X + J.V * Dt;
        FHitResult Wall, Ground;
        const FCollisionObjectQueryParams World(ECC_WorldStatic);
        if (GetWorld()->SweepSingleByObjectType(Wall, J.X, Next, FQuat::Identity, World, FCollisionShape::MakeSphere(14.f)) && !Wall.bStartPenetrating && Wall.ImpactNormal.Z < .5)
        {
            J.V -= Wall.ImpactNormal * (1.35 * FVector::DotProduct(J.V, Wall.ImpactNormal));
            J.V *= .7;
            J.Spin *= -.6f;
        }
        else J.X = Next;
        if (GetWorld()->LineTraceSingleByObjectType(Ground, J.X + FVector(0., 0., 40.), J.X - FVector(0., 0., 500.), World) && Ground.ImpactNormal.Z > .5) J.Floor = float(Ground.ImpactPoint.Z);
        J.Q = (FQuat(J.Axis, J.Spin * Dt) * J.Q).GetNormalized();
    }
    const auto Reach = [&J] { return FMath::Abs(J.Q.GetAxisX().Z) * J.Half.X + FMath::Abs(J.Q.GetAxisY().Z) * J.Half.Y + FMath::Abs(J.Q.GetAxisZ().Z) * J.Half.Z; };
    const double Lies = J.Floor + Reach() - .6;
    if (J.bLies) J.X.Z = Lies;
    else if (J.X.Z < Lies)
    {
        J.X.Z = Lies;
        if (J.V.Z < 0.) J.V.Z *= -.3;
        J.V.X *= .66; J.V.Y *= .66;
        J.Spin *= .62f;
        J.Axis = (J.Axis + FVector(Rng.VRand()) * .5).GetSafeNormal(UE_SMALL_NUMBER, FVector::RightVector);
        if (++J.Bounced > 5 || (J.V.Z < 55. && J.V.SizeSquared2D() < FMath::Square(140.)))
        {
            // It ends on its side.
            const FVector Long = J.Q.GetAxisZ();
            const FVector Flat = Long.GetSafeNormal2D().IsNearlyZero() ? FVector::ForwardVector : Long.GetSafeNormal2D();
            J.Rests = (FQuat::FindBetweenNormals(Long, Flat) * J.Q).GetNormalized();
            J.bLies = true;
        }
    }
    Loose->SetWorldLocationAndRotation(J.X - J.Q.RotateVector(J.Middle), J.Q);
}

void UPalmCrashFx::Water(float Dt)
{
    if (Jets.Num() == 0) return;
    const auto* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0);
    UPalmPuffs* Puffs = UPalmPuffs::In(this);
    const float Late = PalmCity::Now(this).Late;
    for (int32 I = Jets.Num() - 1; I >= 0; --I)
    {
        FJet& J = Jets[I];
        J.Age += Dt;
        const double Away = Cam ? FVector::Dist(J.Pipe, Cam->GetCameraLocation()) : 1.e6;
        if (Away > 11000. && J.Age > 40.f) { StandUp(I); continue; }        // the city sees to it while nobody looks
        Fly(J, Dt);
        // Full pressure for three quarters of a minute, then somebody turns it down, and in the end off.
        const float Force = J.Age < 45.f ? FMath::Min(1.f, J.Age * 5.f) : J.Age < 160.f ? FMath::Max(.16f, 1.f - (J.Age - 45.f) / 22.f) : 0.f;
        if (Force <= 0.f || Away > 9000.) continue;
        if (!J.Puddle.IsValid() && J.Age > .5f && J.Wide == 0.f) { J.Puddle = Pool(J.Pipe + FVector(0., 0., 30.), 90.f, 26.f, nullptr); J.Wide = 20.f; }
        J.Wide += (330.f - J.Wide) * (1.f - FMath::Exp(-.09f * Dt * Force));
        if (J.Puddle.IsValid() && J.Wide > J.Drawn + 3.f) { J.Drawn = J.Wide; J.Puddle->SetRelativeScale3D(FVector(1., J.Wide / 100., J.Wide / 100. * .88)); }
        if (!Puffs) continue;
        if (J.Cloud == 0) J.Cloud = Puffs->NewCloud();
        J.Due += Dt * (Away > 3500. ? 24.f : 46.f) * (.4f + .6f * Force) * (Late > .2f ? .6f : 1.f);
        for (; J.Due >= 1.f; J.Due -= 1.f)
        {
            const bool bCore = Rng.FRand() < .55f;
            FPalmPuff P;
            P.Cloud = J.Cloud;
            P.At = J.Pipe + FVector(Rng.FRandRange(-5.f, 5.f), Rng.FRandRange(-5.f, 5.f), Rng.FRandRange(0.f, 26.f));
            P.V = FVector(Rng.FRandRange(-1.f, 1.f), Rng.FRandRange(-1.f, 1.f), 0.) * (bCore ? 46. : 150.) + FVector(0., 0., Rng.FRandRange(bCore ? 1050.f : 760.f, bCore ? 1360.f : 1180.f) * (.34f + .66f * Force));
            P.Width = bCore ? Rng.FRandRange(17.f, 27.f) : Rng.FRandRange(26.f, 44.f);
            P.Grow = bCore ? Rng.FRandRange(26.f, 46.f) : Rng.FRandRange(55.f, 95.f);
            P.Aspect = bCore ? Rng.FRandRange(2.f, 2.9f) : Rng.FRandRange(1.32f, 1.7f);
            P.Life = Rng.FRandRange(1.15f, 1.9f) * (.55f + .45f * Force);
            P.Opacity = bCore ? Rng.FRandRange(.5f, .72f) : Rng.FRandRange(.22f, .4f);
            P.Dark = -.7f; P.DarkTo = -.45f; P.Shade = .32f;
            P.Rise = -430.f; P.Drag = 1.2f;
            P.Floor = J.Floor;
            Puffs->Add(P);
        }
    }
}

void UPalmCrashFx::Leak(FHurt& H, float Dt)
{
    const USceneComponent* Model = H.Model.Get();
    const float Strength = FMath::Clamp((H.Nose - .3f) / .5f, 0.f, 1.f);
    if (!Wet || Strength <= 0.f) return;
    H.StillFor = H.V.SizeSquared2D() < FMath::Square(45.) ? H.StillFor + Dt : 0.f;
    const FVector Under = Model->GetComponentTransform().TransformPosition(FVector(.36 * H.Size.X, .06 * H.Size.Y, 30.));
    if (H.Puddle.IsValid() && FVector::DistSquared2D(Under, H.PuddleAt) > FMath::Square(130.)) { H.Puddle.Reset(); H.Wide = H.Drawn = 0.f; }
    if (!H.Puddle.IsValid())
    {
        if (H.StillFor < .7f || H.Age > 60.f) return;
        const FLinearColor Coolant(.020f, .026f, .018f);
        UDecalComponent* Decal = Pool(Under, 120.f, 12.f, &Coolant);
        if (!Decal) return;
        H.Puddle = Decal; H.PuddleAt = Under; H.Wide = 10.f; H.Drawn = 0.f;
        UE_LOG(LogTemp, Display, TEXT("PALM_CRASH_FX leak car=%s strength=%.2f"), *GetNameSafe(H.Car.Get()), Strength);
    }
    // It spreads fast at first and never quite stops.
    H.Wide += (46.f + 62.f * Strength - H.Wide) * (1.f - FMath::Exp(-.16f * Dt));
    if (H.Wide > H.Drawn + 1.5f) { H.Drawn = H.Wide; H.Puddle->SetRelativeScale3D(FVector(1., H.Wide / 100., H.Wide / 100. * .82)); }
}

void UPalmCrashFx::Drop(int32 Index)
{
    FHurt& H = HurtList[Index];
    if (H.bLaid)
    {
        --Lifted;
        if (USceneComponent* Model = H.Model.Get()) Model->SetRelativeTransform(H.Base);
    }
    HurtList.RemoveAt(Index);
}

void UPalmCrashFx::PutBack(const AActor& Car)
{
    if (Lifted <= 0) return;
    UPalmCrashFx* Self = Car.GetWorld() ? Car.GetWorld()->GetSubsystem<UPalmCrashFx>() : nullptr;
    FHurt* H = Self ? Self->HurtList.FindByPredicate([&Car](const FHurt& Each) { return Each.Car.Get() == &Car; }) : nullptr;
    if (!H || !H->bLaid) return;
    --Lifted;
    H->bLaid = false;
    if (USceneComponent* Model = H->Model.Get()) Model->SetRelativeTransform(H->Base);
}

bool UPalmCrashFx::Boards(const FHurt& H) { const APalmVehicle* const Car = Cast<APalmVehicle>(H.Car.Get()); return Car && Car->IsBoarding(); }

/** How far the body is drawn into its dent: as far as it is pressed, but for somebody who is or was just at its door. */
FVector UPalmCrashFx::Shift(const FHurt& H)
{
    const FVector Now = H.PressWay * double(H.Pressed);
    return H.bKept ? FMath::Lerp(H.Kept, Now, double(H.KeptEase > 0.f ? FMath::SmoothStep(0.f, H.KeptEase, H.KeptFor) : 0.f)) : Now;
}

void UPalmCrashFx::Keep(FHurt& H)
{
    if (H.bKept && H.KeptEase <= 0.f) return;
    H.Kept = Shift(H);
    H.KeptFor = H.KeptEase = 0.f;
    H.bKept = true;
}

/** It is pressed another way from now on. While he is at the door that waits, and one that is still easing over begins anew from where it is drawn. */
void UPalmCrashFx::Turn(FHurt& H, const FVector& Way, float Deep)
{
    if (Boards(H) || (H.bKept && (FMath::Abs(Deep - H.Deep) > 3.f || !Way.Equals(H.PressWay, .01)))) Keep(H);
    H.PressWay = Way;
}

bool UPalmCrashFx::InAir(const AActor& Car)
{
    const UPalmCrashFx* const Fx = Car.GetWorld() ? Car.GetWorld()->GetSubsystem<UPalmCrashFx>() : nullptr;
    const FHurt* const H = Fx ? Fx->HurtList.FindByPredicate([&Car](const FHurt& Each) { return Each.Car.Get() == &Car; }) : nullptr;
    return H && (H->Hop > 1.f || H->HopV > 60.f || FMath::Abs(H->Tip) > .5f || FMath::Abs(H->TipV) > 6.f);
}

bool UPalmCrashFx::Leans(const FHurt& H) { return H.bKept || H.Hop > .05f || FMath::Abs(H.HopV) > 1.f || FMath::Abs(H.Tip) > .05f || FMath::Abs(H.TipV) > .5f || H.Pressed > .1f; }

FTransform UPalmCrashFx::Leant(const FHurt& H, const FTransform& From)
{
    return FTransform(From.GetRotation() * FQuat(H.TipAbout, FMath::DegreesToRadians(H.Tip)), From.GetLocation() + (H.bKept ? From.GetRotation().RotateVector(Shift(H)) : From.GetRotation().RotateVector(H.PressWay) * double(H.Pressed)) + FVector(0., 0., H.Hop), From.GetScale3D());
}

void UPalmCrashFx::Lean(FHurt& H, USceneComponent& Model)
{
    if (!H.bLaid) { H.Base = Model.GetRelativeTransform(); H.bLaid = true; ++Lifted; }
    Model.SetRelativeTransform(Leant(H, H.Base));
}

void UPalmCrashFx::LayNow(const AActor& Car)
{
    UPalmCrashFx* Self = Car.GetWorld() ? Car.GetWorld()->GetSubsystem<UPalmCrashFx>() : nullptr;
    FHurt* H = Self ? Self->HurtList.FindByPredicate([&Car](const FHurt& Each) { return Each.Car.Get() == &Car; }) : nullptr;
    if (!H || H->bLaid || !Leans(*H)) return;
    if (USceneComponent* Model = H->Model.Get()) Lean(*H, *Model);
}

FTransform UPalmCrashFx::Owed(const AActor& Car)
{
    const UPalmCrashFx* Self = Car.GetWorld() ? Car.GetWorld()->GetSubsystem<UPalmCrashFx>() : nullptr;
    const FHurt* H = Self ? Self->HurtList.FindByPredicate([&Car](const FHurt& Each) { return Each.Car.Get() == &Car; }) : nullptr;
    const USceneComponent* Model = H ? H->Model.Get() : nullptr;
    if (!Model || H->bLaid || !Leans(*H)) return FTransform::Identity;
    const FTransform Has = Model->GetComponentTransform(), Is = Model->GetRelativeTransform();
    return Has.Inverse() * (Leant(*H, Is) * (Is.Inverse() * Has));
}

/** The blast throws the body up from its wheels, tips it away from itself and lets it fall into its springs. A crash moves it on into its own dent. */
void UPalmCrashFx::Hop(FHurt& H, USceneComponent& Model, float Dt)
{
    const bool bBoards = Boards(H);
    if (bBoards && (H.bKept || H.Deep > 0.f)) Keep(H);
    if (H.Deep > 0.f)
    {
        // Once the car gets away from there, the body finds back to its hull on the first two metres.
        const float Want = H.Deep * (1.f - FMath::SmoothStep(10.f, 90.f + 2.4f * H.Deep, float(FVector::Dist2D(H.Was, H.PressAt))));
        H.Pressed = FMath::FInterpTo(H.Pressed, Want, Dt, Want > H.Pressed ? 26.f : 9.f);
        if (Want <= .1f && H.Pressed < .2f) H.Deep = H.Pressed = 0.f;
    }
    if (H.bKept && !bBoards)
    {
        // He is done. No quicker than some 75 cm a second, and not at all if nothing has happened to it meanwhile.
        if (H.KeptEase <= 0.f) H.KeptEase = FMath::Max3(.5f, float(FVector::Dist(H.Kept, H.PressWay * double(H.Pressed))) / 50.f, float(FVector::Dist(H.Kept, H.PressWay * double(H.Deep))) / 50.f);
        H.KeptFor += Dt;
        if (H.KeptFor >= H.KeptEase) { H.bKept = false; H.KeptFor = H.KeptEase = 0.f; }
    }
    if (Leans(H))
    {
        if (!H.bLaid) { H.Base = Model.GetRelativeTransform(); H.bLaid = true; ++Lifted; }
        H.HopV -= 980.f * Dt; H.Hop += H.HopV * Dt;
        if (H.Hop < 0.f) { H.Hop = 0.f; H.HopV = H.HopV < -60.f ? -.26f * H.HopV : 0.f; }
        const int32 Steps = FMath::Clamp(FMath::CeilToInt32(Dt / .017f), 1, 8);
        for (int32 I = 0; I < Steps; ++I) { H.TipV += (-120.f * H.Tip - 7.f * H.TipV) * Dt / Steps; H.Tip += H.TipV * Dt / Steps; }
        Lean(H, Model);
    }
    else if (H.bLaid)
    {
        --Lifted;
        Model.SetRelativeTransform(H.Base);
        H.bLaid = false; H.Hop = H.HopV = H.Tip = H.TipV = 0.f;
    }
}

void UPalmCrashFx::Fire(const FVector& At, FName Rows, float Seconds)
{
    if (!UPalmBlastFx::Enabled(this)) return;
    FActorSpawnParameters Params;
    Params.ObjectFlags |= RF_Transient;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    const auto* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0);
    if (auto* Fx = GetWorld()->SpawnActor<APalmBlastFxActor>(At, FRotator::ZeroRotator, Params))
    {
        Fx->CameraAway = Cam ? float(FVector::Dist(Cam->GetCameraLocation(), At)) : -1.f;
        Fx->Begin(Rows, { Rows }, Seconds, nullptr, FVector::ForwardVector, 60.f);
    }
}

void UPalmCrashFx::Cars(float Dt)
{
    const auto* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0);
    UPalmPuffs* Puffs = UPalmPuffs::In(this);
    const float Late = PalmCity::Now(this).Late;
    const bool bLaid = UPalmDents::In(this) != nullptr;
    for (int32 I = HurtList.Num() - 1; I >= 0; --I)
    {
        FHurt& H = HurtList[I];
        AActor* Car = H.Car.Get();
        USceneComponent* Model = H.Model.Get();
        if (!Car || !Model) { Drop(I); continue; }
        H.Age += Dt;
        const FVector Here = Car->GetActorLocation();
        FVector Pace = Dt > 0.f ? (Here - H.Was) / Dt : FVector::ZeroVector;
        if (Pace.SizeSquared() > FMath::Square(8000.)) Pace = FVector::ZeroVector;        // put somewhere else
        H.V = FMath::Lerp(H.V, Pace, FMath::Min(1.f, 12.f * Dt));
        H.Was = Here;

        if (!bLaid) Hop(H, *Model, Dt);
        if (H.Age > 150.f && H.Burn <= 0.f && H.Pressed <= .1f && !H.bKept) { Drop(I); continue; }
        if (Car->IsHidden()) continue;
        H.Burn = FMath::Max(0.f, H.Burn - Dt);
        const double Away = Cam ? FVector::Dist(Here, Cam->GetCameraLocation()) : 1.e6;
        if (Away > 9000.) continue;
        Leak(H, Dt);
        if (!Puffs) continue;

        const FTransform Frame = Model->GetComponentTransform();
        const float Thrift = (Away > 3500. ? .5f : 1.f) * (Late > .2f ? .6f : 1.f), Floor = float(Frame.GetLocation().Z);
        if (H.Steam == 0) { H.Steam = Puffs->NewCloud(); H.Smoke = Puffs->NewCloud(); }

        // The radiator: it hisses out at once, and after half a minute there is little left.
        const float Steam = FMath::Clamp((H.Nose - .24f) / .42f, 0.f, 1.f) * (.16f + .84f * FMath::Exp(-FMath::Max(0.f, H.Age - 9.f) / 20.f)) * (H.Burn > 0.f ? .25f : 1.f);
        if (H.Nose > .27f && H.Age > .12f && H.Age < 95.f)
        {
            const float Gush = FMath::Clamp(1.f - (H.Age - .12f) / .9f, 0.f, 1.f);         // the moment it bursts
            H.SteamDue += Dt * (4.f + 11.f * Steam + 26.f * Gush * Steam) * Thrift;
            for (; H.SteamDue >= 1.f; H.SteamDue -= 1.f)
            {
                FPalmPuff P;
                P.Cloud = H.Steam;
                P.At = Frame.TransformPosition(FVector(H.Size.X * Rng.FRandRange(.35f, .455f), H.Size.Y * Rng.FRandRange(-.3f, .3f), H.Size.Z * Rng.FRandRange(.44f, .6f)));
                P.V = H.V * .55 + Frame.TransformVectorNoScale(FVector(Rng.FRandRange(-10.f, 70.f), Rng.FRandRange(-60.f, 60.f), Rng.FRandRange(60.f, 190.f) * (.5f + .6f * Steam) * (1.f + 1.1f * Gush)));
                P.Width = Rng.FRandRange(12.f, 26.f); P.Grow = Rng.FRandRange(46.f, 88.f) * (.6f + .5f * Steam);
                P.Life = Rng.FRandRange(1.1f, 2.3f) * (.75f + .5f * Steam);
                P.Opacity = Rng.FRandRange(.3f, .5f) * (.45f + .75f * Steam);
                P.Dark = -.55f; P.DarkTo = -.35f; P.Shade = .38f;
                P.Rise = Rng.FRandRange(60.f, 125.f); P.Drag = 1.9f;
                P.Floor = Floor;
                Puffs->Add(P);
            }
        }
        // The engine: thin blue-grey at first, black when it is done for.
        const float Smoke = FMath::Clamp((H.Engine - .56f) / .34f, 0.f, 1.f) * (.3f + .7f * FMath::Exp(-FMath::Max(0.f, H.Age - 25.f) / 35.f));
        const float Flame = FMath::Clamp(H.Burn / 5.f, 0.f, 1.f);
        if ((Smoke > .02f && H.Age > .5f) || Flame > 0.f)
        {
            H.SmokeDue += Dt * FMath::Max(3.f + 5.f * Smoke, 10.f * Flame) * Thrift;
            const double Behind = H.bEngineBehind ? -.33 : .3;
            for (; H.SmokeDue >= 1.f; H.SmokeDue -= 1.f)
            {
                const bool bBlack = Rng.FRand() < Flame;
                FPalmPuff P;
                P.Cloud = H.Smoke;
                P.At = Frame.TransformPosition(FVector(H.Size.X * (bBlack ? Rng.FRandRange(-.28f, .36f) : float(Behind) + Rng.FRandRange(-.06f, .06f)), H.Size.Y * Rng.FRandRange(-.3f, .3f), H.Size.Z * (bBlack ? Rng.FRandRange(.65f, 1.f) : .62f)));
                P.V = H.V * .5 + FVector(Rng.FRandRange(-40.f, 40.f), Rng.FRandRange(-40.f, 40.f), bBlack ? Rng.FRandRange(170.f, 330.f) : Rng.FRandRange(60.f, 140.f));
                P.Width = bBlack ? Rng.FRandRange(48.f, 88.f) : Rng.FRandRange(20.f, 38.f);
                P.Grow = bBlack ? Rng.FRandRange(80.f, 140.f) : Rng.FRandRange(60.f, 100.f);
                P.Life = bBlack ? Rng.FRandRange(2.8f, 5.2f) : Rng.FRandRange(1.8f, 3.4f);
                P.Opacity = bBlack ? Rng.FRandRange(.6f, .9f) * Flame : Rng.FRandRange(.2f, .42f) * (.4f + .6f * Smoke);
                P.Dark = bBlack ? 1.f : FMath::Lerp(.4f, .85f, Smoke); P.DarkTo = P.Dark * .62f; P.Shade = .34f;
                P.Rise = bBlack ? Rng.FRandRange(170.f, 280.f) : Rng.FRandRange(80.f, 140.f); P.Drag = 1.5f;
                P.Floor = Floor;
                Puffs->Add(P);
            }
        }
        if (Flame > 0.f && (H.FireDue -= Dt) <= 0.f)
        {
            // The rows stand where they are lit, so a car that still rolls gets new ones after a moment.
            const float Turn = H.V.SizeSquared2D() > FMath::Square(60.) ? .7f : 6.f;
            H.FireDue = Turn;
            Fire(Frame.TransformPosition(FVector(.12 * H.Size.X, 0., .5 * H.Size.Z)), Turn < 1.f ? TEXT("CarFireShort") : TEXT("CarFire"), Turn + 3.f);
        }
    }
}

void UPalmCrashFx::Tick(float Dt)
{
    if (!bReady || Dt <= 0.f) return;
    if (FoldsWere != int32(Folds()))
    {
        if (FoldsWere >= 0) for (TActorIterator<APalmVehicle> It(GetWorld()); It; ++It) UPalmCarWreck::Redraw(**It);
        FoldsWere = Folds();
        if (!Folds()) for (FHurt& H : HurtList) H.PressAt = FVector(1.e9);      // it eases back from where it leans
    }
    if (!GCrashFx)
    {
        if (HurtList.Num() == 0 && SlideList.Num() == 0 && Fires.Num() == 0 && Streaks.IsEmpty() && Jets.Num() == 0 && MarkedList.Num() == 0) { bool bAny = false; for (const FPool& P : Pools) bAny |= P.Part.IsValid() && P.Part->GetVisibleFlag(); if (!bAny) return; }
        while (HurtList.Num()) Drop(HurtList.Num() - 1);
        while (Jets.Num()) StandUp(Jets.Num() - 1);
        for (const FMarked& M : MarkedList) M.Clean();
        for (FSlide& Each : SlideList) Each.Hush();
        SlideList.Reset(); Fires.Reset(); Streaks.Reset(); MarkedList.Reset();
        Lit = 0.f;
        for (FPool& Pool : Pools) { for (FChip& C : Pool.Chips) C.State = 0; Pool.bStale = true; }
        for (const auto& Puddle : Puddles) if (Puddle.IsValid()) Puddle->DestroyComponent();
        Puddles.Reset();
    }
    Watch();
    Slides(Dt);
    Cars(Dt);
    Water(Dt);
    MoveChips(Dt);
    MoveSparks(Dt);
    Flicker(Dt);
}
