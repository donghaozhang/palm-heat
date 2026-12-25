#include "PalmYardShape.h"

#include "Engine/StaticMesh.h"
#include "MaterialDomain.h"
#include "Materials/Material.h"
#include "MeshDescription.h"
#include "PhysicsEngine/BodySetup.h"
#include "StaticMeshAttributes.h"

namespace
{
constexpr int32 Steps = 6;          // of red, of green and of blue in the picture of squares

// What ground looks like where no paint lies on it, for the picture that has no grain.
FColor Plain(float Stuff)
{
    const FColor Grounds[] = {FColor(168, 152, 120), FColor(92, 90, 88), FColor(186, 180, 168), FColor(150, 142, 128), FColor(92, 122, 56), FColor(92, 70, 50), FColor(92, 90, 88), FColor(196, 176, 142)};
    return Grounds[FMath::Clamp(FMath::RoundToInt32(Stuff), 0, 7)];
}
}

FColor FPalmYardCast::Square(int32 I)
{
    const auto Is = [](int32 Step) { return uint8(Step * 255 / (Steps - 1)); };
    return I < Steps * Steps * Steps ? FColor(Is(I / (Steps * Steps)), Is(I / Steps % Steps), Is(I % Steps)) : FColor::Black;
}

FPalmYardCast FPalmYardCast::Of(const FPalmYardShape& From, bool bSquares)
{
    FPalmYardCast Is;
    if (From.Index.Num() < 3 || From.Corners.Num() < 3) return Is;
    Is.Shape = MakeShared<FMeshDescription>();
    FMeshDescription& Shape = *Is.Shape;
    FStaticMeshAttributes Parts(Shape);
    Parts.Register();
    Parts.GetVertexInstanceUVs().SetNumChannels(2);
    auto Ps = Parts.GetVertexPositions();
    auto Nor = Parts.GetVertexInstanceNormals(); auto Tan = Parts.GetVertexInstanceTangents(); auto Sign = Parts.GetVertexInstanceBinormalSigns();
    auto Uvs = Parts.GetVertexInstanceUVs(); auto Colours = Parts.GetVertexInstanceColors();
    Shape.ReserveNewVertices(From.Corners.Num());
    Shape.ReserveNewVertexInstances(From.Corners.Num());
    Shape.ReserveNewTriangles(From.Index.Num() / 3);
    const FPolygonGroupID Group = Shape.CreatePolygonGroup();
    Parts.GetPolygonGroupMaterialSlotNames()[Group] = TEXT("S0");

    TArray<FVertexInstanceID> At;
    At.Reserve(From.Corners.Num());
    for (const FPalmYardShape::FCorner& C : From.Corners)
    {
        const FVertexID Point = Shape.CreateVertex();
        Ps[Point] = C.At;
        const FVertexInstanceID V = Shape.CreateVertexInstance(Point);
        At.Add(V);
        Nor[V] = C.Normal;
        Tan[V] = (C.Along - C.Normal * FVector3f::DotProduct(C.Along, C.Normal)).GetSafeNormal();
        // The second way of the pictures is the cross product of the two in the measure of the yard; the mesh has that in a mirror when the wall is on the right.
        Sign[V] = float(From.Hand);
        const FColor Seen(uint8(C.Hex >> 16), uint8(C.Hex >> 8), uint8(C.Hex));
        // The mesh packs a colour as one sees it out of the one that light is counted in.
        const FLinearColor Light(Seen);
        Colours[V] = FVector4f(Light.R, Light.G, Light.B, FMath::Clamp(C.Thick, 0.f, 1.f));
        if (bSquares)
        {
            const bool bGround = C.Stuff < 7.5f;
            const FColor Bare = Plain(C.Stuff);
            const auto Step = [&](uint8 Paint, uint8 Under) { return FMath::Clamp(FMath::RoundToInt32((bGround ? FMath::Lerp(float(Under), float(Paint), C.Thick) : float(Paint) * FMath::Lerp(.8f, 1.f, C.Thick)) * (Steps - 1) / 255.f), 0, Steps - 1); };
            const int32 I = (Step(Seen.R, Bare.R) * Steps + Step(Seen.G, Bare.G)) * Steps + Step(Seen.B, Bare.B);
            Uvs.Set(V, 0, FVector2f((I % 16 + .5f) / 16.f, (I / 16 + .5f) / 16.f));
        }
        else Uvs.Set(V, 0, FVector2f(C.Stuff, C.Dirt));
        Uvs.Set(V, 1, C.Lay);
    }
    for (int32 I = 0; I + 2 < From.Index.Num(); I += 3)
    {
        const FVertexInstanceID V[3] = {At[From.Index[I]], At[From.Index[I + 1]], At[From.Index[I + 2]]};
        Shape.CreateTriangle(Group, TArrayView<const FVertexInstanceID>(V, 3));
        ++Is.Tris;
    }
    return Is;
}

TArray<FPalmYardCast> FPalmYardCast::Pieces(const FPalmYardShape& From, bool bSquares, int32 Most)
{
    TArray<FPalmYardCast> All;
    const int32 Tris = From.Tris(), Count = FMath::DivideAndRoundUp(Tris, FMath::Max(1, Most));
    if (Count == 1) All.Add(Of(From, bSquares));
    TArray<int32> Now;
    for (int32 K = 0; Count > 1 && K < Count; ++K)
    {
        FPalmYardShape Part;
        Part.Hand = From.Hand;
        Now.Init(INDEX_NONE, From.Corners.Num());
        const int32 End = int32(int64(Tris) * (K + 1) / Count) * 3;
        for (int32 I = int32(int64(Tris) * K / Count) * 3; I < End; ++I)
        {
            int32& Its = Now[From.Index[I]];
            if (Its == INDEX_NONE) Its = Part.Corners.Add(From.Corners[From.Index[I]]);
            Part.Index.Add(Its);
        }
        All.Add(Of(Part, bSquares));
    }
    All.RemoveAll([](const FPalmYardCast& Each) { return Each.Tris == 0; });
    return All;
}

UStaticMesh* FPalmYardCast::Mesh(UObject* Outer, UMaterialInterface* Skin, TConstArrayView<FSolid> Solids) const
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
        for (const FSolid& Each : Solids)
        {
            FKBoxElem& Box = Body->AggGeom.BoxElems.Emplace_GetRef(float(Each.Half.X * 2.), float(Each.Half.Y * 2.), float(Each.Half.Z * 2.));
            Box.Center = Each.Middle;
            Box.Rotation = FRotator(0., Each.Yaw, 0.);
        }
    }
    return Made;
}
