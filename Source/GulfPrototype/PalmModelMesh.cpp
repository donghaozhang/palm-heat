#include "PalmModel.h"

#include "Engine/StaticMesh.h"
#include "MaterialDomain.h"
#include "Materials/Material.h"
#include "MeshDescription.h"
#include "PhysicsEngine/BodySetup.h"
#include "StaticMeshAttributes.h"

FPalmCast FPalmCast::Of(const FPalmModel& Model)
{
    FPalmCast Is;
    if (Model.Faces.Num() == 0) return Is;
    Is.Shape = MakeShared<FMeshDescription>();
    FMeshDescription& Shape = *Is.Shape;
    FStaticMeshAttributes Parts(Shape);
    Parts.Register();
    Parts.GetVertexInstanceUVs().SetNumChannels(1);
    auto Ps = Parts.GetVertexPositions();
    auto Nor = Parts.GetVertexInstanceNormals(); auto Tan = Parts.GetVertexInstanceTangents(); auto Sign = Parts.GetVertexInstanceBinormalSigns();
    auto Uvs = Parts.GetVertexInstanceUVs(); auto Colours = Parts.GetVertexInstanceColors();
    Shape.ReserveNewVertices(Model.Faces.Num() * 2);
    Shape.ReserveNewVertexInstances(Model.Faces.Num() * 2);
    Shape.ReserveNewTriangles(Model.Faces.Num());

    FPolygonGroupID Groups[FPalmModel::Slots];
    for (int32 S = 0; S < FPalmModel::Slots; ++S)
    {
        Groups[S] = FPolygonGroupID(INDEX_NONE);
        if (!Model.Faces.ContainsByPredicate([S](const FPalmFace& F) { return F.Slot == S; })) continue;
        Groups[S] = Shape.CreatePolygonGroup();
        Parts.GetPolygonGroupMaterialSlotNames()[Groups[S]] = FName(*FString::Printf(TEXT("S%d"), S));
        Is.Slots.Add(S);
    }

    // The two halves of a flat quad share the corners of their seam.
    FVertexInstanceID Seam[2];
    const FPalmFace* Before = nullptr;
    FVector3f BeforeN = FVector3f::ZeroVector;
    for (const FPalmFace& F : Model.Faces)
    {
        const FVector3f N = FVector3f::CrossProduct(F.P[2] - F.P[0], F.P[1] - F.P[0]).GetSafeNormal();
        if (N.IsNearlyZero() || F.Slot < 0 || F.Slot >= FPalmModel::Slots) { Before = nullptr; continue; }
        // The way of the picture's U, as a room behind a pane is looked up by it; any way does where the picture is one colour.
        const FVector3f E = F.P[1] - F.P[0], G = F.P[2] - F.P[0];
        const FVector2f Ue = F.Uv[1] - F.Uv[0], Ug = F.Uv[2] - F.Uv[0];
        const float Det = Ue.X * Ug.Y - Ug.X * Ue.Y;
        FVector3f T = FMath::Abs(Det) > 1.e-9f ? (E * Ug.Y - G * Ue.Y) / Det : E, B = FMath::Abs(Det) > 1.e-9f ? (G * Ue.X - E * Ug.X) / Det : FVector3f::CrossProduct(N, E);
        T = (T - N * FVector3f::DotProduct(T, N)).GetSafeNormal();
        if (T.IsNearlyZero()) T = E.GetSafeNormal();
        const float Hand = FVector3f::DotProduct(FVector3f::CrossProduct(N, T), B) < 0.f ? -1.f : 1.f;
        const bool bSeam = Before && Before->Slot == F.Slot && Before->P[0] == F.P[0] && Before->P[1] == F.P[2] && Before->Uv[0] == F.Uv[0] && Before->Uv[1] == F.Uv[2] && FVector3f::DotProduct(N, BeforeN) > .9999f;
        FVertexInstanceID V[3];
        for (int32 K = 0; K < 3; ++K)
        {
            if (bSeam && K != 1) { V[K] = Seam[K ? 1 : 0]; continue; }
            const FVertexID Point = Shape.CreateVertex();
            Ps[Point] = F.P[K];
            V[K] = Shape.CreateVertexInstance(Point);
            Nor[V[K]] = N;
            Tan[V[K]] = T;
            Sign[V[K]] = Hand;
            Colours[V[K]] = FVector4f(1.f, 1.f, 1.f, 1.f);
            Uvs.Set(V[K], 0, F.Uv[K]);
        }
        Shape.CreateTriangle(Groups[F.Slot], TArrayView<const FVertexInstanceID>(V, 3));
        ++Is.Tris;
        Seam[0] = V[0];
        Seam[1] = V[1];
        Before = bSeam ? nullptr : &F;
        BeforeN = N;
    }
    if (Is.Tris == 0) Is.Shape.Reset();
    return Is;
}

UStaticMesh* FPalmCast::Mesh(UObject* Outer, TConstArrayView<UMaterialInterface*> Skins, TConstArrayView<FBox> Solids) const
{
    if (!Shape.IsValid() || !Outer) return nullptr;
    UStaticMesh* const Made = NewObject<UStaticMesh>(Outer, NAME_None, RF_Transient);
    Made->bSupportRayTracing = false;
    // The packaged game does not measure how dense the picture is and wants to be told.
    for (const int32 S : Slots)
        Made->GetStaticMaterials().Add_GetRef(FStaticMaterial(Skins.IsValidIndex(S) && Skins[S] ? Skins[S] : UMaterial::GetDefaultMaterial(MD_Surface), FName(*FString::Printf(TEXT("S%d"), S)))).UVChannelData = FMeshUVChannelInfo(100.f);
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
