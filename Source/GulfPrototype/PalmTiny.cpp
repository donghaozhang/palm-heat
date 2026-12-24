#include "PalmTiny.h"

#include "PalmMap.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/LevelStreaming.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "MaterialDomain.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"

bool FPalmBlack::Look(const UWorld* World)
{
    const float Cover = UPalmMapStage::Cover(World);
    bNow = Cover >= 1.f;
    if (!bNow) bGround = true;
    if (!World || bGround) return Cover <= 0.f || bNow;
    // The same question the picture waits for, answered a little earlier: no level is on its way, and none has been added for a while.
    int32 Count = 0, Coming = 0;
    for (const ULevelStreaming* const Each : World->GetStreamingLevels())
    {
        if (!Each) continue;
        ++Count;
        Coming += Each->ShouldBeVisible() && !Each->IsLevelVisible() ? 1 : 0;
    }
    Calm = Coming == 0 && Count == Levels ? Calm + 1 : 0;
    Levels = Count;
    bGround = Calm >= 20;
    return true;
}

void FPalmTiny::Tri(const FVector& A, const FVector& B, const FVector& C, int32 Slot)
{
    FTri& T = Tris.AddDefaulted_GetRef();
    T.P[0] = FVector3f(A); T.P[1] = FVector3f(B); T.P[2] = FVector3f(C);
    T.Uv[0] = FVector2f(0.f, 0.f); T.Uv[1] = FVector2f(1.f, 0.f); T.Uv[2] = FVector2f(1.f, 1.f);
    T.Slot = Slot;
}

void FPalmTiny::Quad(const FVector& A, const FVector& B, const FVector& C, const FVector& D, int32 Slot)
{
    Tri(A, B, C, Slot);
    Tri(A, C, D, Slot);
    Tris.Last().Uv[0] = FVector2f(0.f, 0.f); Tris.Last().Uv[1] = FVector2f(1.f, 1.f); Tris.Last().Uv[2] = FVector2f(0.f, 1.f);
}

void FPalmTiny::Box(const FVector& Centre, const FVector& Half, int32 Slot)
{
    const auto At = [&](int32 X, int32 Y, int32 Z) { return Centre + FVector(X ? Half.X : -Half.X, Y ? Half.Y : -Half.Y, Z ? Half.Z : -Half.Z); };
    Quad(At(1, 0, 1), At(1, 1, 1), At(1, 1, 0), At(1, 0, 0), Slot);
    Quad(At(0, 1, 1), At(0, 0, 1), At(0, 0, 0), At(0, 1, 0), Slot);
    Quad(At(1, 1, 1), At(0, 1, 1), At(0, 1, 0), At(1, 1, 0), Slot);
    Quad(At(0, 0, 1), At(1, 0, 1), At(1, 0, 0), At(0, 0, 0), Slot);
    Quad(At(0, 0, 1), At(0, 1, 1), At(1, 1, 1), At(1, 0, 1), Slot);
    Quad(At(0, 1, 0), At(0, 0, 0), At(1, 0, 0), At(1, 1, 0), Slot);
}

void FPalmTiny::Loft(TConstArrayView<FRing> Rings, int32 Sides, int32 Slot)
{
    if (Rings.Num() < 2 || Sides < 3) return;
    const auto At = [&](int32 R, int32 S)
    {
        const FRing& Ring = Rings[R];
        const double Angle = 2. * UE_DOUBLE_PI * (S % Sides) / Sides;
        return FVector(Ring.X, FMath::Sin(Angle) * Ring.Wide, Ring.Z + FMath::Cos(Angle) * Ring.High);
    };
    for (int32 R = 0; R + 1 < Rings.Num(); ++R)
        for (int32 S = 0; S < Sides; ++S) Quad(At(R + 1, S), At(R + 1, S + 1), At(R, S + 1), At(R, S), Slot);
    const int32 Last = Rings.Num() - 1;
    const FVector Back(Rings[0].X, 0., Rings[0].Z), Front(Rings[Last].X, 0., Rings[Last].Z);
    for (int32 S = 0; S < Sides; ++S)
    {
        Tri(Back, At(0, S), At(0, S + 1), Slot);
        Tri(Front, At(Last, S + 1), At(Last, S), Slot);
    }
}

UStaticMesh* FPalmTiny::Make(UObject* Outer, TConstArrayView<UMaterialInterface*> Slots, bool bBothSides) const
{
    if (Tris.Num() == 0 || !Outer) return nullptr;
    FMeshDescription Shape;
    FStaticMeshAttributes Parts(Shape);
    Parts.Register();
    Parts.GetVertexInstanceUVs().SetNumChannels(1);
    auto Ps = Parts.GetVertexPositions();
    auto Nor = Parts.GetVertexInstanceNormals(); auto Tan = Parts.GetVertexInstanceTangents(); auto Sign = Parts.GetVertexInstanceBinormalSigns();
    auto Uvs = Parts.GetVertexInstanceUVs(); auto Colours = Parts.GetVertexInstanceColors();

    UStaticMesh* const Mesh = NewObject<UStaticMesh>(Outer, NAME_None, RF_Transient);
    Mesh->bSupportRayTracing = false;
    TArray<FPolygonGroupID> Groups;
    for (int32 S = 0; S < Slots.Num(); ++S)
    {
        const FName Name(*FString::Printf(TEXT("S%d"), S));
        // The packaged game does not measure how dense the picture is and wants to be told.
        Mesh->GetStaticMaterials().Add_GetRef(FStaticMaterial(Slots[S] ? Slots[S] : UMaterial::GetDefaultMaterial(MD_Surface), Name)).UVChannelData = FMeshUVChannelInfo(100.f);
        const bool bUsed = Tris.ContainsByPredicate([S](const FTri& T) { return T.Slot == S; });
        Groups.Add(bUsed ? Shape.CreatePolygonGroup() : FPolygonGroupID(INDEX_NONE));
        if (bUsed) Parts.GetPolygonGroupMaterialSlotNames()[Groups[S]] = Name;
    }

    int32 Good = 0;
    for (const FTri& T : Tris)
    {
        if (!Slots.IsValidIndex(T.Slot)) continue;
        const FVector3f N = FVector3f::CrossProduct(T.P[2] - T.P[0], T.P[1] - T.P[0]).GetSafeNormal();
        if (N.IsNearlyZero()) continue;         // the tip of a body
        const FVector3f Along = (T.P[1] - T.P[0]).GetSafeNormal();
        for (int32 Face = 0; Face < (bBothSides ? 2 : 1); ++Face)
        {
            FVertexInstanceID V[3];
            for (int32 K = 0; K < 3; ++K)
            {
                const int32 From = Face ? 2 - K : K;
                const FVertexID Point = Shape.CreateVertex();
                Ps[Point] = T.P[From];
                V[K] = Shape.CreateVertexInstance(Point);
                Nor[V[K]] = Face ? -N : N;
                Tan[V[K]] = Along;
                Sign[V[K]] = 1.f;
                Colours[V[K]] = FVector4f(1.f, 1.f, 1.f, 1.f);
                Uvs.Set(V[K], 0, T.Uv[From]);
            }
            Shape.CreateTriangle(Groups[T.Slot], TArrayView<const FVertexInstanceID>(V, 3));
            ++Good;
        }
    }
    if (Good == 0) return nullptr;
    UStaticMesh::FBuildMeshDescriptionsParams Build;
    Build.bMarkPackageDirty = false; Build.bCommitMeshDescription = false; Build.bFastBuild = true; Build.bBuildSimpleCollision = false;
    UStaticMesh::FBuildMeshDescriptionsLODParams Lod;
    Lod.bUseFullPrecisionUVs = true;
    Build.PerLODOverrides.Add(Lod);
    return Mesh->BuildFromMeshDescriptions({&Shape}, Build) ? Mesh : nullptr;
}

UMaterialInstanceDynamic* PalmTinyPaint(UObject* Outer, const FLinearColor& Tint, float Rough)
{
    UMaterialInterface* const Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/Destruction/M_ImpactChip.M_ImpactChip"));
    UMaterialInstanceDynamic* const Paint = Base ? UMaterialInstanceDynamic::Create(Base, Outer) : nullptr;
    if (!Paint) return nullptr;
    Paint->SetVectorParameterValue(TEXT("Tint"), Tint);
    Paint->SetScalarParameterValue(TEXT("Roughness"), Rough);
    Paint->SetScalarParameterValue(TEXT("Metallic"), 0.f);
    return Paint;
}

UMaterialInstanceDynamic* PalmTinyLight(UObject* Outer, const FLinearColor& Glow)
{
    UMaterialInterface* const Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/HotelNew/M_LB_Spark.M_LB_Spark"));
    UMaterialInstanceDynamic* const Light = Base ? UMaterialInstanceDynamic::Create(Base, Outer) : nullptr;
    if (Light) Light->SetVectorParameterValue(TEXT("Glow"), Glow);
    return Light;
}

AActor* PalmTinyHolder(UWorld& World)
{
    FActorSpawnParameters Params;
    Params.ObjectFlags |= RF_Transient;
    AActor* const Holder = World.SpawnActor<AActor>(Params);
    if (!Holder) return nullptr;
    USceneComponent* const Root = NewObject<USceneComponent>(Holder, NAME_None, RF_Transient);
    Holder->SetRootComponent(Root);
    Root->RegisterComponent();
    return Holder;
}

UInstancedStaticMeshComponent* PalmTinyMany(AActor* Holder, UStaticMesh* Mesh, bool bShadow, bool bRegister)
{
    if (!IsValid(Holder) || !Mesh) return nullptr;
    UInstancedStaticMeshComponent* const Part = NewObject<UInstancedStaticMeshComponent>(Holder, NAME_None, RF_Transient);
    Holder->AddInstanceComponent(Part);
    Part->SetMobility(EComponentMobility::Movable);
    Part->SetCanEverAffectNavigation(false);
    Part->SetStaticMesh(Mesh);
    Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Part->SetGenerateOverlapEvents(false);
    Part->SetCastShadow(bShadow);
    Part->SetReceivesDecals(false);
    Part->SetVisibleInRayTracing(false);
    Part->bAffectDistanceFieldLighting = false;
    Part->bAffectDynamicIndirectLighting = false;
    Part->SetupAttachment(Holder->GetRootComponent());
    if (bRegister) Part->RegisterComponent();
    return Part;
}

bool FPalmSwarm::Start(AActor* Holder, UStaticMesh* Mesh, int32 Count, bool bShadow, const FVector& Where)
{
    UInstancedStaticMeshComponent* const Many = PalmTinyMany(Holder, Mesh, bShadow, false);
    Part = Many;
    if (!Many) return false;
    At.Init(FTransform(FQuat::Identity, Where, FVector(.001)), Count);
    Many->AddInstances(At, false, true);
    Many->RegisterComponent();
    return true;
}

void FPalmSwarm::Park(int32 I)
{
    if (At.IsValidIndex(I)) At[I].SetScale3D(FVector(.001));
}

void FPalmSwarm::Flush()
{
    // The changed places go to the renderer by themselves, and with them the bounds; to mark all of it as changed would build it anew every frame.
    if (UInstancedStaticMeshComponent* const Many = Part.Get(); Many && Many->GetInstanceCount() == At.Num()) Many->BatchUpdateInstancesTransforms(0, At, true, false, false);
}

void FPalmSwarm::Show(bool bShow)
{
    if (UInstancedStaticMeshComponent* const Many = Part.Get(); Many && Many->GetVisibleFlag() != bShow) Many->SetVisibility(bShow);
}
