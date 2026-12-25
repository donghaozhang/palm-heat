#include "PalmThin.h"

#include "PalmTiny.h"
#include "Engine/StaticMesh.h"
#include "Materials/Material.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"

UStaticMesh* PalmThin(UObject* Outer, const FPalmTiny& Of, TConstArrayView<UMaterialInterface*> Slots, float Sky, float Creased)
{
    if (!Outer || Of.Tris.Num() == 0 || Slots.Num() == 0) return nullptr;
    FMeshDescription Shape;
    FStaticMeshAttributes Parts(Shape);
    Parts.Register();
    Parts.GetVertexInstanceUVs().SetNumChannels(1);
    auto Ps = Parts.GetVertexPositions();
    auto Nor = Parts.GetVertexInstanceNormals(); auto Tan = Parts.GetVertexInstanceTangents(); auto Sign = Parts.GetVertexInstanceBinormalSigns();
    auto Uvs = Parts.GetVertexInstanceUVs(); auto Colours = Parts.GetVertexInstanceColors();

    UStaticMesh* const Mesh = NewObject<UStaticMesh>(Outer, NAME_None, RF_Transient);
    Mesh->bSupportRayTracing = false;
    TArray<FPolygonGroupID, TInlineAllocator<8>> Groups;
    for (int32 S = 0; S < Slots.Num(); ++S)
    {
        const FName Name(*FString::Printf(TEXT("S%d"), S));
        Mesh->GetStaticMaterials().Add_GetRef(FStaticMaterial(Slots[S] ? Slots[S] : UMaterial::GetDefaultMaterial(MD_Surface), Name)).UVChannelData = FMeshUVChannelInfo(100.f);
        const bool bUsed = Of.Tris.ContainsByPredicate([S](const FPalmTiny::FTri& T) { return T.Slot == S; });
        Groups.Add(bUsed ? Shape.CreatePolygonGroup() : FPolygonGroupID(INDEX_NONE));
        if (bUsed) Parts.GetPolygonGroupMaterialSlotNames()[Groups[S]] = Name;
    }

    int32 Good = 0;
    for (const FPalmTiny::FTri& T : Of.Tris)
    {
        if (!Slots.IsValidIndex(T.Slot)) continue;
        const FVector3f N = FVector3f::CrossProduct(T.P[2] - T.P[0], T.P[1] - T.P[0]).GetSafeNormal();
        if (N.IsNearlyZero()) continue;
        for (const bool bFar : {false, true})
        {
            FVertexInstanceID V[3];
            for (int32 K = 0; K < 3; ++K)
            {
                const int32 From = bFar ? 2 - K : K;
                const FVector3f& P = T.P[From];
                FVector3f Is = bFar ? -N : N;
                Is.Z = FMath::Lerp(Is.Z, 1.f, Sky);
                if (Creased > 0.f)
                {
                    // The same for all that meet in this corner, or the triangles would be seen.
                    const float Way = 2.399963f * (FMath::RoundToInt32(P.X * .5f) * 7 + FMath::RoundToInt32(P.Y * .5f) * 3);
                    Is += FVector3f(FMath::Cos(Way), FMath::Sin(Way), 0.f) * Creased;
                }
                if (!Is.Normalize()) Is = FVector3f(0.f, 0.f, 1.f);
                FVector3f Along = (T.P[1] - T.P[0]).GetSafeNormal();
                Along = (Along - Is * (Along | Is)).GetSafeNormal();
                const FVertexID Point = Shape.CreateVertex();
                Ps[Point] = P;
                V[K] = Shape.CreateVertexInstance(Point);
                Nor[V[K]] = Is;
                Tan[V[K]] = Along.IsNearlyZero() ? FVector3f(1.f, 0.f, 0.f) : Along;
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
