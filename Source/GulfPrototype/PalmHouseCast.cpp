#include "PalmHouseModel.h"

#include "Engine/StaticMesh.h"
#include "MaterialDomain.h"
#include "Materials/Material.h"
#include "MeshDescription.h"
#include "PhysicsEngine/BodySetup.h"
#include "StaticMeshAttributes.h"

FPalmHouseCast FPalmHouseCast::Of(const FPalmHouseModel& Model, bool bSquares)
{
    FPalmHouseCast Is;
    if (Model.Index.Num() < 3 || Model.Corners.Num() < 3) return Is;
    Is.Shape = MakeShared<FMeshDescription>();
    FMeshDescription& Shape = *Is.Shape;
    FStaticMeshAttributes Parts(Shape);
    Parts.Register();
    Parts.GetVertexInstanceUVs().SetNumChannels(1);
    auto Ps = Parts.GetVertexPositions();
    auto Nor = Parts.GetVertexInstanceNormals(); auto Tan = Parts.GetVertexInstanceTangents(); auto Sign = Parts.GetVertexInstanceBinormalSigns();
    auto Uvs = Parts.GetVertexInstanceUVs(); auto Colours = Parts.GetVertexInstanceColors();
    Shape.ReserveNewVertices(Model.Corners.Num());
    Shape.ReserveNewVertexInstances(Model.Corners.Num());
    Shape.ReserveNewTriangles(Model.Index.Num() / 3);
    const FPolygonGroupID Group = Shape.CreatePolygonGroup();
    Parts.GetPolygonGroupMaterialSlotNames()[Group] = TEXT("S0");

    // The mesh packs a colour as one sees it out of the one that light is counted in; what it is made of goes along as the alpha.
    TArray<FVector4f> Paint;
    for (int32 I = 0; I < PalmHouseInk::Inks; ++I)
    {
        const FLinearColor Seen = PalmHouseInk::Seen(I), Light = FLinearColor(FColor(uint8(FMath::RoundToInt32(Seen.R * 255.f)), uint8(FMath::RoundToInt32(Seen.G * 255.f)), uint8(FMath::RoundToInt32(Seen.B * 255.f))));
        Paint.Add(FVector4f(Light.R, Light.G, Light.B, (PalmHouseInk::Kind(I) + .25f) / 255.f));
    }

    TArray<FVertexInstanceID> At;
    At.Reserve(Model.Corners.Num());
    for (const FPalmHouseModel::FCorner& C : Model.Corners)
    {
        const FVertexID Point = Shape.CreateVertex();
        Ps[Point] = C.P;
        const FVertexInstanceID V = Shape.CreateVertexInstance(Point);
        At.Add(V);
        // A metre of wall is a metre of its grain, upright on whatever stands.
        const bool bLies = FMath::Abs(C.N.Z) > .72f;
        const FVector3f Along = bLies ? FVector3f(1.f, 0.f, 0.f) : FVector3f(-C.N.Y, C.N.X, 0.f).GetSafeNormal(), T = (Along - C.N * FVector3f::DotProduct(Along, C.N)).GetSafeNormal();
        const FVector3f Up = bLies ? FVector3f(0.f, 1.f, 0.f) : FVector3f(0.f, 0.f, -1.f);
        Nor[V] = C.N;
        Tan[V] = T;
        Sign[V] = FVector3f::DotProduct(FVector3f::CrossProduct(C.N, T), Up) < 0.f ? -1.f : 1.f;
        const int32 Ink = FMath::Clamp(C.Ink, 0, PalmHouseInk::Inks - 1);
        Colours[V] = Paint[Ink];
        Uvs.Set(V, 0, bSquares ? FVector2f((Ink % 16 + .5f) / 16.f, (Ink / 16 + .5f) / 16.f) : FVector2f(FVector3f::DotProduct(C.P, Along), FVector3f::DotProduct(C.P, Up)) / 100.f);
    }
    for (int32 I = 0; I + 2 < Model.Index.Num(); I += 3)
    {
        const FVertexInstanceID V[3] = {At[Model.Index[I]], At[Model.Index[I + 1]], At[Model.Index[I + 2]]};
        Shape.CreateTriangle(Group, TArrayView<const FVertexInstanceID>(V, 3));
        ++Is.Tris;
    }
    return Is;
}

TArray<FPalmHouseCast> FPalmHouseCast::Parts(const FPalmHouseModel& Model, bool bSquares, int32 Most)
{
    TArray<FPalmHouseCast> All;
    const int32 Tris = Model.Tris(), Count = FMath::DivideAndRoundUp(Tris, FMath::Max(1, Most));
    if (Count == 1) All.Add(Of(Model, bSquares));
    TArray<int32> Now;
    for (int32 K = 0; Count > 1 && K < Count; ++K)
    {
        FPalmHouseModel Part;
        Now.Init(INDEX_NONE, Model.Corners.Num());
        const int32 End = int32(int64(Tris) * (K + 1) / Count) * 3;
        for (int32 I = int32(int64(Tris) * K / Count) * 3; I < End; ++I)
        {
            int32& Its = Now[Model.Index[I]];
            if (Its == INDEX_NONE) Its = Part.Corners.Add(Model.Corners[Model.Index[I]]);
            Part.Index.Add(Its);
        }
        All.Add(Of(Part, bSquares));
    }
    All.RemoveAll([](const FPalmHouseCast& Each) { return Each.Tris == 0; });
    return All;
}

UStaticMesh* FPalmHouseCast::Mesh(UObject* Outer, UMaterialInterface* Skin, TConstArrayView<FBox> Solids) const
{
    if (!Shape.IsValid() || Tris == 0 || !Outer) return nullptr;
    UStaticMesh* const Made = NewObject<UStaticMesh>(Outer, NAME_None, RF_Transient);
    Made->bSupportRayTracing = false;
    // The packaged game does not measure how dense the picture is and wants to be told.
    Made->GetStaticMaterials().Add_GetRef(FStaticMaterial(Skin ? Skin : UMaterial::GetDefaultMaterial(MD_Surface), TEXT("S0"))).UVChannelData = FMeshUVChannelInfo(100.f);
    UStaticMesh::FBuildMeshDescriptionsParams Build;
    Build.bMarkPackageDirty = false; Build.bCommitMeshDescription = false; Build.bFastBuild = true; Build.bBuildSimpleCollision = false;
    UStaticMesh::FBuildMeshDescriptionsLODParams Lod;
    Lod.bUseFullPrecisionUVs = true;
    Build.PerLODOverrides.Add(Lod);
    if (!Made->BuildFromMeshDescriptions({Shape.Get()}, Build)) return nullptr;
    if (UBodySetup* const Body = Solids.Num() ? Made->GetBodySetup() : nullptr)
    {
        // Boxes only: there is nothing to cook, which the packaged game could not do.
        Body->CollisionTraceFlag = CTF_UseSimpleAsComplex;
        Body->bNeverNeedsCookedCollisionData = true;
        for (const FBox& Each : Solids)
        {
            const FVector Size = Each.GetSize();
            FKBoxElem& Box = Body->AggGeom.BoxElems.Emplace_GetRef(float(Size.X), float(Size.Y), float(Size.Z));
            Box.Center = Each.GetCenter();
        }
    }
    return Made;
}
