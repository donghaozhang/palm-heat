#include "PalmStreetCanvas.h"

#include "Algo/Sort.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "MaterialDomain.h"
#include "Materials/Material.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshResources.h"

namespace PalmStreetCanvas
{
namespace
{
constexpr float Slope = .86f, Hem = .89f;       // down the picture: where the slope ends, and from where on it hangs
constexpr double Stand = 6.8;                    // how far the rafters hold it off the boards
constexpr int32 Rows = 14, Round = 3, Hang = 5, Columns = 10;
// Of those, what is enough from afar: every second one down the slope, the turn round the bar in one, and the end of what hangs, for that falls straight. To the side the points
// where the tongues begin, end and are longest.
constexpr int32 FarDown[] = {0, 2, 4, 6, 8, 10, 12, Rows, Rows + Round, Rows + Round + Hang}, FarAcross[] = {0, 1, 3, 5, 7, 9, Columns};
static_assert(Rows == 14 && Columns == 10, "FarDown and FarAcross are picked from these");
constexpr double FarOff = 1.2 * 960.;          // so many centimetres is it off at the most, along the hem; times half the width of the picture in points

double Chance(int32 A, int32 B, uint32 Seed) { return ((HashCombine(HashCombine(GetTypeHash(A), GetTypeHash(B) * 31u), Seed) * 2654435761u) >> 8) / double(1 << 24); }
double Soft(double X) { X = FMath::Clamp(X, 0., 1.); return X * X * (3. - 2. * X); }
double Spots(double X, double Y, uint32 Seed)
{
    const int32 I = FMath::FloorToInt32(X), J = FMath::FloorToInt32(Y);
    const double S = Soft(X - I), T = Soft(Y - J);
    return FMath::Lerp(FMath::Lerp(Chance(I, J, Seed), Chance(I + 1, J, Seed), S), FMath::Lerp(Chance(I, J + 1, Seed), Chance(I + 1, J + 1, Seed), S), T);
}

// Where the cloth is, by how far along the canopy and how far down the picture.
struct FCloth
{
    FVector Head, Along, Down, Up, Out;
    double Long, Bay, Tongue;
    uint32 Seed;

    double Lift(double Y, double S) const
    {
        const double U = FMath::Frac(Y / Bay), T = FMath::Clamp(S / Long, 0., 1.), Free = FMath::Pow(FMath::Max(FMath::Sin(UE_DOUBLE_PI * T), 0.), .6);
        const int32 Which = FMath::FloorToInt32(Y / Bay);
        // Straight over the rafters, slack between them, and no bay as slack as the next.
        double H = Stand - (4.2 + 1.7 * Chance(Which, 3, Seed)) * 4. * U * (1. - U) * Free;
        for (const double End : {0., Long})
        {
            const double A = (U < .5 ? U : 1. - U) * Bay, B = FMath::Abs(S - End), R = FMath::Sqrt(A * A + B * B);
            H += .6 * FMath::Exp(-R / 34.) * Soft(R / 9.) * FMath::Cos(8. * FMath::Atan2(B, A) + 6. * Chance(Which + (U < .5 ? 0 : 1), End > 0. ? 7 : 8, Seed)) * Free;
        }
        return FMath::Max(.8, H + (.9 * (Spots(Y / 23., S / 88., Seed + 1u) - .5) + .5 * (Spots(Y / 11., S / 60., Seed + 2u) - .5)) * Free);
    }
    FVector At(double Y, double V) const
    {
        const FVector Base = Head + Along * Y;
        if (V <= Slope) { const double S = V / Slope * Long; return Base + Down * S + Up * Lift(Y, S); }
        const FVector End = Base + Down * Long + Up * Stand, Turn = End + Down * 4.5, Top = End + Out * 7.5 - FVector(0., 0., 6.5);
        if (V <= Hem) { const double T = (V - Slope) / (Hem - Slope); return End * FMath::Square(1. - T) + Turn * (2. * T * (1. - T)) + Top * (T * T); }
        const double T = (V - Hem) / (1. - Hem), Drop = 14.5 + 5.5 * FMath::Pow(FMath::Abs(FMath::Sin(UE_DOUBLE_PI * Y / Tongue)), .7);
        return Top - FVector(0., 0., Drop * T) + Out * (T * (1.1 * FMath::Sin(Y / 8.7 + 5. * Spots(Y / 70., 0., Seed + 4u)) + 2.4 * (Spots(Y / 38., 0., Seed + 5u) - .4)));
    }
};

// A mesh on its way, with a section for each paint.
struct FSeam
{
    FPalmCast Is;
    TArray<FPolygonGroupID> Groups;
    TVertexAttributesRef<FVector3f> Where;
    TVertexInstanceAttributesRef<FVector3f> Normals, Tangents;
    TVertexInstanceAttributesRef<float> Signs;
    TVertexInstanceAttributesRef<FVector2f> Uvs;
    TVertexInstanceAttributesRef<FVector4f> Colours;

    explicit FSeam(int32 Paints)
    {
        Is.Shape = MakeShared<FMeshDescription>();
        FStaticMeshAttributes Has(*Is.Shape);
        Has.Register();
        Has.GetVertexInstanceUVs().SetNumChannels(1);
        Where = Has.GetVertexPositions();
        Normals = Has.GetVertexInstanceNormals(); Tangents = Has.GetVertexInstanceTangents(); Signs = Has.GetVertexInstanceBinormalSigns();
        Uvs = Has.GetVertexInstanceUVs(); Colours = Has.GetVertexInstanceColors();
        for (int32 S = 0; S < Paints; ++S)
        {
            const FPolygonGroupID Made = Is.Shape->CreatePolygonGroup();
            Has.GetPolygonGroupMaterialSlotNames()[Made] = FName(*FString::Printf(TEXT("S%d"), S));
            Groups.Add(Made);
            Is.Slots.Add(S);
        }
    }
    FVertexInstanceID Point(const FVector3f& P, const FVector3f& N, const FVector3f& T, float Hand, const FVector2f& Uv)
    {
        const FVertexID Id = Is.Shape->CreateVertex();
        Where[Id] = P;
        const FVertexInstanceID V = Is.Shape->CreateVertexInstance(Id);
        Normals[V] = N; Tangents[V] = T; Signs[V] = Hand; Colours[V] = FVector4f(1.f, 1.f, 1.f, 1.f);
        Uvs.Set(V, 0, Uv);
        return V;
    }
    FVertexInstanceID Like(const FSeam& Other, FVertexInstanceID V)
    {
        return Point(Other.Where[Other.Is.Shape->GetVertexInstanceVertex(V)], Other.Normals[V], Other.Tangents[V], Other.Signs[V], Other.Uvs.Get(V, 0));
    }
    void Tri(int32 Group, FVertexInstanceID A, FVertexInstanceID B, FVertexInstanceID C)
    {
        const FMeshDescription& Mesh = *Is.Shape;
        const FVector3f Pa = Where[Mesh.GetVertexInstanceVertex(A)], Pb = Where[Mesh.GetVertexInstanceVertex(B)], Pc = Where[Mesh.GetVertexInstanceVertex(C)];
        const FVector3f Face = FVector3f::CrossProduct(Pc - Pa, Pb - Pa);
        if (Face.SizeSquared() < 1.e-6f) return;
        const bool bTurn = FVector3f::DotProduct(Face, Normals[A]) < 0.f;
        const FVertexInstanceID Three[] = {A, bTurn ? C : B, bTurn ? B : C};
        Is.Shape->CreateTriangle(Groups[Group], MakeArrayView(Three));
        ++Is.Tris;
    }
    /** A net of so many points to the side, each so many down. */
    void Lay(int32 Group, TConstArrayView<FVertexInstanceID> Net, int32 Wide, int32 High)
    {
        for (int32 C = 0; C + 1 < Wide; ++C)
            for (int32 K = 0; K + 1 < High; ++K)
            {
                const FVertexInstanceID A = Net[C * High + K], D = Net[(C + 1) * High + K], E = Net[(C + 1) * High + K + 1], F = Net[C * High + K + 1];
                Tri(Group, A, D, E); Tri(Group, A, E, F);
            }
    }
    /** What closes an end of the cloth: pairs of points from its head to its foot. */
    void Close(int32 Group, TConstArrayView<FVertexInstanceID> Rim)
    {
        for (int32 K = 0; K + 3 < Rim.Num(); K += 2) { Tri(Group, Rim[K], Rim[K + 1], Rim[K + 3]); Tri(Group, Rim[K], Rim[K + 3], Rim[K + 2]); }
    }
};
}

void Gather(const UInstancedStaticMeshComponent& Part, const FBox& Within, TArray<FBoard>& Into)
{
    const UStaticMesh* const Mesh = Part.GetStaticMesh();
    if (!Mesh || Mesh->GetFName() != TEXT("Cube") || !Part.GetMaterial(0)) return;
    const FVector Whole = Mesh->GetBoundingBox().GetSize();
    for (int32 I = 0; I < Part.GetInstanceCount(); ++I)
    {
        FTransform T;
        if (!Part.GetInstanceTransform(I, T, true) || !Within.IsInside(T.GetLocation())) continue;
        const FVector Size = Whole * T.GetScale3D().GetAbs();
        int32 By[] = {0, 1, 2};
        Algo::Sort(By, [&](int32 A, int32 B) { return Size[A] > Size[B]; });
        const auto Axis = [&](int32 K) { return T.GetUnitAxis(K == 0 ? EAxis::X : K == 1 ? EAxis::Y : EAxis::Z); };
        if (Size[By[0]] < 110. || Size[By[0]] > 420. || Size[By[1]] < 25. || Size[By[1]] > 95. || Size[By[2]] > 9. || Size[By[0]] < Size[By[1]] * 1.4) continue;
        FBoard One;
        One.Down = Axis(By[0]); One.Up = Axis(By[2]);
        if (One.Down.Z > 0.) One.Down = -One.Down;
        if (One.Up.Z < 0.) One.Up = -One.Up;
        if (One.Down.Z > -.35 || One.Down.Z < -.92 || FMath::Abs(Axis(By[1]).Z) > .04) continue;
        One.Middle = T.GetLocation(); One.Long = Size[By[0]]; One.Wide = Size[By[1]]; One.Thick = Size[By[2]];
        One.Paint = Part.GetMaterial(0);
        Into.Add(One);
    }
}

void Sort(TArray<FBoard>&& All, TArray<FCanopy>& Into)
{
    while (All.Num())
    {
        FCanopy Is;
        Is.Boards.Add(All.Pop());
        const FVector Along = Is.Boards[0].Down.GetSafeNormal2D() ^ FVector::UpVector;
        for (const double Way : {1., -1.})
            for (bool bMore = true; bMore;)
            {
                const FBoard Last = Way > 0. ? Is.Boards.Last() : Is.Boards[0];
                const int32 Next = All.IndexOfByPredicate([&](const FBoard& B)
                {
                    const FVector To = B.Middle - Last.Middle;
                    const double Far = (To | Along) * Way, Step = (B.Wide + Last.Wide) * .5;
                    return FMath::Abs(Far - Step) < 5. && (To - Along * (To | Along)).Size() < 4. && (B.Down | Last.Down) > .9995 && FMath::Abs(B.Long - Last.Long) < 3.;
                });
                bMore = Next != INDEX_NONE;
                if (!bMore) break;
                Is.Boards.Insert(All[Next], Way > 0. ? Is.Boards.Num() : 0);
                All.RemoveAtSwap(Next);
            }
        if (Is.Boards.Num() >= 3) Into.Add(MoveTemp(Is));
    }
}

FPalmCast Sew(const FCanopy& Of, const FVector& Origin, uint32 Seed, TConstArrayView<UMaterialInterface*> Paints, FPalmCast* Far)
{
    if (Far) *Far = FPalmCast();
    if (Of.Boards.Num() == 0) return FPalmCast();
    const FBoard& First = Of.Boards[0];
    FCloth Cloth;
    Cloth.Down = First.Down; Cloth.Up = First.Up; Cloth.Out = First.Down.GetSafeNormal2D(); Cloth.Along = Cloth.Out ^ FVector::UpVector;
    Cloth.Long = First.Long; Cloth.Seed = Seed;
    Cloth.Bay = First.Wide * FMath::Max(1, FMath::RoundToInt32(120. / First.Wide));
    Cloth.Tongue = First.Wide / FMath::Max(1, FMath::RoundToInt32(First.Wide / 30.));
    Cloth.Head = First.Middle - Cloth.Down * (First.Long * .5) + Cloth.Up * (First.Thick * .5) - Cloth.Along * (First.Wide * .5) - Origin;

    FSeam Near(Paints.Num()), Rough(Far ? Paints.Num() : 0);
    TArray<float, TInlineAllocator<32>> Down;
    for (int32 K = 0; K <= Rows; ++K) Down.Add(Slope * K / Rows);
    for (int32 K = 1; K <= Round; ++K) Down.Add(FMath::Lerp(Slope, Hem, float(K) / Round));
    for (int32 K = 1; K <= Hang; ++K) Down.Add(FMath::Lerp(Hem, 1.f, float(K) / Hang));

    double Y0 = 0.;
    int32 Was = INDEX_NONE;
    TArray<FVertexInstanceID> Front, Back, Some;
    for (int32 B = 0; B < Of.Boards.Num(); ++B)
    {
        const FBoard& Board = Of.Boards[B];
        const int32 Group = FMath::Max(0, Paints.IndexOfByKey(Board.Paint));
        // Another width of cloth than its neighbour, one way round or the other.
        int32 Which = int32(Chance(B, 11, Seed) * Widths) % Widths;
        if (Which == Was) Which = (Which + 1) % Widths;
        Was = Which;
        const bool bFlip = Chance(B, 12, Seed) < .5;
        Front.Reset(); Back.Reset();
        for (int32 C = 0; C <= Columns; ++C)
        {
            const double X = double(C) / Columns, Y = Y0 + Board.Wide * X;
            const float U = (Which + FMath::Lerp(.006f, .994f, bFlip ? 1.f - float(X) : float(X))) / Widths;
            for (const float V : Down)
            {
                const FVector P = Cloth.At(Y, V), Dy = Cloth.At(Y + .6, V) - Cloth.At(Y - .6, V), Dv = Cloth.At(Y, FMath::Min(V + .004f, 1.f)) - Cloth.At(Y, FMath::Max(V - .004f, 0.f));
                FVector N = (Dy ^ Dv).GetSafeNormal();
                if ((N | (Cloth.Up + Cloth.Out)) < 0.) N = -N;
                FVector T = bFlip ? -Dy : Dy;
                T = (T - N * (T | N)).GetSafeNormal();
                const float Hand = ((N ^ T) | Dv) < 0. ? -1.f : 1.f;
                Front.Add(Near.Point(FVector3f(P), FVector3f(N), FVector3f(T), Hand, FVector2f(U, V)));
                if (V >= Slope) Back.Add(Near.Point(FVector3f(P - N * .35), FVector3f(-N), FVector3f(T), -Hand, FVector2f(U, V)));
            }
        }
        const int32 High = Down.Num(), Low = Back.Num() / (Columns + 1);
        Near.Lay(Group, Front, Columns + 1, High);
        Near.Lay(Group, Back, Columns + 1, Low);
        if (Far)
        {
            const int32 LowDown[] = {0, Low - 1 - Hang, Low - 1};
            Some.Reset();
            for (const int32 C : FarAcross) for (const int32 K : FarDown) Some.Add(Rough.Like(Near, Front[C * High + K]));
            Rough.Lay(Group, Some, UE_ARRAY_COUNT(FarAcross), UE_ARRAY_COUNT(FarDown));
            Some.Reset();
            for (const int32 C : FarAcross) for (const int32 K : LowDown) Some.Add(Rough.Like(Near, Back[C * Low + K]));
            Rough.Lay(Group, Some, UE_ARRAY_COUNT(FarAcross), UE_ARRAY_COUNT(LowDown));
        }
        // Both ends are closed down to the boards.
        for (const int32 End : {0, 1})
            if (End ? B == Of.Boards.Num() - 1 : B == 0)
            {
                const double Y = End ? Y0 + Board.Wide : 0.;
                const FVector N = Cloth.Along * (End ? 1. : -1.);
                TArray<FVertexInstanceID> Rim;
                for (int32 K = 0; K <= Rows; ++K)
                {
                    const double S = double(K) / Rows * Cloth.Long;
                    const float U = (Which + .5f) / Widths, V = Down[K];
                    Rim.Add(Near.Point(FVector3f(Cloth.At(Y, V)), FVector3f(N), FVector3f(Cloth.Up), 1.f, FVector2f(U, V)));
                    Rim.Add(Near.Point(FVector3f(Cloth.Head + Cloth.Along * Y + Cloth.Down * S - Cloth.Up * .4), FVector3f(N), FVector3f(Cloth.Up), 1.f, FVector2f(U + .02f, V)));
                }
                Near.Close(Group, Rim);
                if (!Far) continue;
                Some.Reset();
                for (const int32 K : FarDown) if (K <= Rows) { Some.Add(Rough.Like(Near, Rim[K * 2])); Some.Add(Rough.Like(Near, Rim[K * 2 + 1])); }
                Rough.Close(Group, Some);
            }
        Y0 += Board.Wide;
    }
    if (Near.Is.Tris == 0) Near.Is.Shape.Reset();
    else if (Far && Rough.Is.Tris > 0) *Far = MoveTemp(Rough.Is);
    return MoveTemp(Near.Is);
}

UStaticMesh* Mesh(UObject* Outer, const FPalmCast& Near, const FPalmCast& Far, TConstArrayView<UMaterialInterface*> Paints)
{
    if (!Near.Shape.IsValid() || !Far.Shape.IsValid() || !Outer) return Near.Mesh(Outer, Paints);
    UStaticMesh* const Made = NewObject<UStaticMesh>(Outer, NAME_None, RF_Transient);
    Made->bSupportRayTracing = false;
    Made->NeverStream = true;           // there is no file from which the finer one could be loaded again
    for (const int32 S : Near.Slots)
        Made->GetStaticMaterials().Add_GetRef(FStaticMaterial(Paints.IsValidIndex(S) && Paints[S] ? Paints[S] : UMaterial::GetDefaultMaterial(MD_Surface), FName(*FString::Printf(TEXT("S%d"), S)))).UVChannelData = FMeshUVChannelInfo(100.f);
    UStaticMesh::FBuildMeshDescriptionsParams Build;
    Build.bMarkPackageDirty = false; Build.bCommitMeshDescription = false; Build.bFastBuild = true; Build.bBuildSimpleCollision = false;
    UStaticMesh::FBuildMeshDescriptionsLODParams Lod;
    Lod.bUseFullPrecisionUVs = true;
    Build.PerLODOverrides.Add(Lod);
    Build.PerLODOverrides.Add(Lod);
    if (!Made->BuildFromMeshDescriptions({Near.Shape.Get(), Far.Shape.Get()}, Build) || !Made->GetRenderData() || Made->GetRenderData()->LODResources.Num() < 2) return Near.Mesh(Outer, Paints);
    // How large it is in the picture, as the engine reckons it, is 16/9 R / (t D): R its half length, D from its middle, t the tangent of half the angle the picture is wide.
    // The near end is off by less than a point from D = R + FarOff / t on, which comes to this for a wide lens, and a little farther off than need be for a long one.
    FStaticMeshRenderData& Data = *Made->GetRenderData();
    const float R = float(Data.Bounds.SphereRadius), At = R * 1.78f / (R + float(FarOff));
    Data.ScreenSize[0].Default = FMath::Max(1.f, 2.f * At);
    Data.ScreenSize[1].Default = At;
    return Made;
}
}
