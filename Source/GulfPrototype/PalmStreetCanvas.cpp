#include "PalmStreetCanvas.h"

#include "Algo/Sort.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "StaticMeshAttributes.h"

namespace PalmStreetCanvas
{
namespace
{
constexpr float Slope = .86f, Hem = .89f;       // down the picture: where the slope ends, and from where on it hangs
constexpr double Stand = 6.8;                    // how far the rafters hold it off the boards
constexpr int32 Rows = 14, Round = 3, Hang = 5, Columns = 10;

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

FPalmCast Sew(const FCanopy& Of, const FVector& Origin, uint32 Seed, TConstArrayView<UMaterialInterface*> Paints)
{
    FPalmCast Is;
    if (Of.Boards.Num() == 0) return Is;
    const FBoard& First = Of.Boards[0];
    FCloth Cloth;
    Cloth.Down = First.Down; Cloth.Up = First.Up; Cloth.Out = First.Down.GetSafeNormal2D(); Cloth.Along = Cloth.Out ^ FVector::UpVector;
    Cloth.Long = First.Long; Cloth.Seed = Seed;
    Cloth.Bay = First.Wide * FMath::Max(1, FMath::RoundToInt32(120. / First.Wide));
    Cloth.Tongue = First.Wide / FMath::Max(1, FMath::RoundToInt32(First.Wide / 30.));
    Cloth.Head = First.Middle - Cloth.Down * (First.Long * .5) + Cloth.Up * (First.Thick * .5) - Cloth.Along * (First.Wide * .5) - Origin;

    Is.Shape = MakeShared<FMeshDescription>();
    FMeshDescription& Mesh = *Is.Shape;
    FStaticMeshAttributes Has(Mesh);
    Has.Register();
    Has.GetVertexInstanceUVs().SetNumChannels(1);
    auto Where = Has.GetVertexPositions();
    auto Normals = Has.GetVertexInstanceNormals(); auto Tangents = Has.GetVertexInstanceTangents(); auto Signs = Has.GetVertexInstanceBinormalSigns();
    auto Uvs = Has.GetVertexInstanceUVs(); auto Colours = Has.GetVertexInstanceColors();
    TArray<FPolygonGroupID> Groups;
    for (int32 S = 0; S < Paints.Num(); ++S)
    {
        const FPolygonGroupID Made = Mesh.CreatePolygonGroup();
        Has.GetPolygonGroupMaterialSlotNames()[Made] = FName(*FString::Printf(TEXT("S%d"), S));
        Groups.Add(Made);
        Is.Slots.Add(S);
    }
    const auto Point = [&](const FVector& P, const FVector& N, const FVector& T, float Hand, const FVector2f& Uv)
    {
        const FVertexID Id = Mesh.CreateVertex();
        Where[Id] = FVector3f(P);
        const FVertexInstanceID V = Mesh.CreateVertexInstance(Id);
        Normals[V] = FVector3f(N); Tangents[V] = FVector3f(T); Signs[V] = Hand; Colours[V] = FVector4f(1.f, 1.f, 1.f, 1.f);
        Uvs.Set(V, 0, Uv);
        return V;
    };
    const auto Tri = [&](FPolygonGroupID Group, FVertexInstanceID A, FVertexInstanceID B, FVertexInstanceID C)
    {
        const FVector3f Pa = Where[Mesh.GetVertexInstanceVertex(A)], Pb = Where[Mesh.GetVertexInstanceVertex(B)], Pc = Where[Mesh.GetVertexInstanceVertex(C)];
        const FVector3f Face = FVector3f::CrossProduct(Pc - Pa, Pb - Pa);
        if (Face.SizeSquared() < 1.e-6f) return;
        const bool bTurn = FVector3f::DotProduct(Face, Normals[A]) < 0.f;
        const FVertexInstanceID Three[] = {A, bTurn ? C : B, bTurn ? B : C};
        Mesh.CreateTriangle(Group, MakeArrayView(Three));
        ++Is.Tris;
    };
    TArray<float, TInlineAllocator<32>> Down;
    for (int32 K = 0; K <= Rows; ++K) Down.Add(Slope * K / Rows);
    for (int32 K = 1; K <= Round; ++K) Down.Add(FMath::Lerp(Slope, Hem, float(K) / Round));
    for (int32 K = 1; K <= Hang; ++K) Down.Add(FMath::Lerp(Hem, 1.f, float(K) / Hang));

    double Y0 = 0.;
    int32 Was = INDEX_NONE;
    TArray<FVertexInstanceID> Front, Back;
    for (int32 B = 0; B < Of.Boards.Num(); ++B)
    {
        const FBoard& Board = Of.Boards[B];
        const FPolygonGroupID Group = Groups[FMath::Max(0, Paints.IndexOfByKey(Board.Paint))];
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
                Front.Add(Point(P, N, T, Hand, FVector2f(U, V)));
                if (V >= Slope) Back.Add(Point(P - N * .35, -N, T, -Hand, FVector2f(U, V)));
            }
        }
        const auto Lay = [&](const TArray<FVertexInstanceID>& Net, int32 High)
        {
            for (int32 C = 0; C < Columns; ++C)
                for (int32 K = 0; K + 1 < High; ++K)
                {
                    const FVertexInstanceID A = Net[C * High + K], D = Net[(C + 1) * High + K], E = Net[(C + 1) * High + K + 1], F = Net[C * High + K + 1];
                    Tri(Group, A, D, E); Tri(Group, A, E, F);
                }
        };
        Lay(Front, Down.Num());
        Lay(Back, Back.Num() / (Columns + 1));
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
                    Rim.Add(Point(Cloth.At(Y, V), N, Cloth.Up, 1.f, FVector2f(U, V)));
                    Rim.Add(Point(Cloth.Head + Cloth.Along * Y + Cloth.Down * S - Cloth.Up * .4, N, Cloth.Up, 1.f, FVector2f(U + .02f, V)));
                }
                for (int32 K = 0; K < Rows; ++K) { Tri(Group, Rim[K * 2], Rim[K * 2 + 1], Rim[K * 2 + 3]); Tri(Group, Rim[K * 2], Rim[K * 2 + 3], Rim[K * 2 + 2]); }
            }
        Y0 += Board.Wide;
    }
    if (Is.Tris == 0) Is.Shape.Reset();
    return Is;
}
}
