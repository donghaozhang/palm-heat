#include "PalmFacadeTrim.h"

#include "PalmCityState.h"
#include "PalmCoastSurface.h"
#include "PalmFacadeShape.h"
#include "PalmFrontage.h"
#include "PalmMap.h"
#include "PalmMapBeachOursShapes.h"
#include "PalmModel.h"
#include "PalmPicture.h"
#include "Async/Async.h"
#include "Chaos/TriangleMeshImplicitObject.h"
#include "CollisionQueryParams.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/HitResult.h"
#include "Engine/Level.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstance.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PhysicsEngine/BodySetup.h"
#include "StaticMeshAttributes.h"

namespace
{
TAutoConsoleVariable<int32> CVarTrim(TEXT("palm.FacadeTrim"), 1, TEXT("1 = windows, posts and wall feet of the promenade have mouldings with a depth of their own. 0 = as the map has them."));
TAutoConsoleVariable<int32> CVarTrimWindows(TEXT("palm.FacadeTrim.Windows"), 1, TEXT("1 = a moulded band and a sill round the openings of the walls. 0 = none."));
TAutoConsoleVariable<int32> CVarTrimRound(TEXT("palm.FacadeTrim.Round"), 1, TEXT("1 = a deep ring round the round windows. 0 = none."));
TAutoConsoleVariable<int32> CVarTrimPosts(TEXT("palm.FacadeTrim.Posts"), 1, TEXT("1 = the posts of the porches have a foot and a head. 0 = none."));
TAutoConsoleVariable<int32> CVarTrimCurved(TEXT("palm.FacadeTrim.Curved"), 1, TEXT("1 = the skirting goes round bends and corners, too. 0 = flat walls only."));
TAutoConsoleVariable<int32> CVarTrimLow(TEXT("palm.FacadeTrim.Low"), 1, TEXT("1 = the walls of terraces, ramps and lanes have a skirting, too. 0 = the houses only."));
TAutoConsoleVariable<int32> CVarTrimSeam(TEXT("palm.FacadeTrim.Seam"), 1, TEXT("1 = a joint with dust and damp in it between those walls and the ground. 0 = none."));
TAutoConsoleVariable<int32> CVarTrimReveal(TEXT("palm.FacadeTrim.Reveal"), 1, TEXT("1 = the sides of the openings are dark towards their frames, and so is the wall under their sills. 0 = nothing of it."));
TAutoConsoleVariable<int32> CVarTrimSlim(TEXT("palm.FacadeTrim.Slim"), 1, TEXT("1 = the ring round a round window stands 4 cm before its pane. 0 = 10 cm."));
TAutoConsoleVariable<int32> CVarTrimFoot(TEXT("palm.FacadeTrim.Foot"), 1, TEXT("1 = a skirting along the foot of the walls, with damp, mud and lost paint on it. 0 = none."));

// The same strip as in PalmStreetKit: from the pavement to the back of the first row.
constexpr double AvenueFrom = 2500., AvenueTo = 38500., Pavement = -900., Deepest = -2750.;
constexpr int32 Dots = 1024;
constexpr double SkirtHigh = 28., SkirtProud = 2.8;
constexpr double LowHigh = 13., LowProud = 2.2;         // of a wall that one can sit on
constexpr double AloneHigh = 18., AloneProud = 2.2;     // of a high one that stands alone: it is thin, and round its end a high skirting looks like a tile
constexpr int32 FootSlot = 0, TrimSlot = 1, DustSlot = 2, SlotCount = 3;

int32 Asked()
{
    if (!CVarTrim.GetValueOnGameThread()) return 0;
    return 1 | (CVarTrimWindows.GetValueOnGameThread() ? 2 : 0) | (CVarTrimRound.GetValueOnGameThread() ? 4 : 0) | (CVarTrimPosts.GetValueOnGameThread() ? 8 : 0) | (CVarTrimFoot.GetValueOnGameThread() ? 16 : 0)
        | (CVarTrimCurved.GetValueOnGameThread() ? 32 : 0) | (CVarTrimLow.GetValueOnGameThread() ? 64 : 0) | (CVarTrimSeam.GetValueOnGameThread() ? 128 : 0)
        | (CVarTrimReveal.GetValueOnGameThread() ? 256 : 0) | (CVarTrimSlim.GetValueOnGameThread() ? 512 : 0);
}

PalmFacade::FVec To(const FVector& V) { return {V.X, V.Y, V.Z}; }
FVector From(const PalmFacade::FVec& V) { return FVector(V.X, V.Y, V.Z); }

bool Named(const UMaterialInterface* Paint, TConstArrayView<const TCHAR*> Words)
{
    for (int32 Deep = 0; Paint && Deep < 6; ++Deep)
    {
        const FString Is = Paint->GetName();
        for (const TCHAR* const Word : Words) if (Is.Contains(Word)) return true;
        const UMaterialInstance* const Copy = Cast<UMaterialInstance>(Paint);
        Paint = Copy ? Copy->Parent.Get() : nullptr;
    }
    return false;
}
// The words PalmMapBeachOursPaint knows the walls and the mouldings of the houses by.
const TCHAR* const WallWords[] = {TEXT("Stucco"), TEXT("CladdedWall"), TEXT("BlockBrick"), TEXT("Plaster_Out")};
// The walls of terraces, ramps, lanes and gardens.
const TCHAR* const LowWords[] = {TEXT("LandscapeTrim")};
const TCHAR* const TrimWords[] = {TEXT("BuildingTrim"), TEXT("BuildingDeco"), TEXT("BuildingArch")};

FLinearColor Colour(const UMaterialInterface* Paint)
{
    FLinearColor Is = FLinearColor::White;
    if (Paint) for (const TCHAR* const Name : {TEXT("Albedo Color"), TEXT("Tint"), TEXT("Color")}) if (Paint->GetVectorParameterValue(FName(Name), Is)) break;
    Is.R = FMath::Clamp(Is.R, .02f, 1.f); Is.G = FMath::Clamp(Is.G, .02f, 1.f); Is.B = FMath::Clamp(Is.B, .02f, 1.f); Is.A = 1.f;
    return Is;
}

// As in PalmRoofs: the triangles the walls stop a bullet with.
bool Shape(UStaticMesh& Mesh, std::vector<PalmFacade::FVec>& Points, std::vector<int>& Tris)
{
    UBodySetup* const Setup = Mesh.GetBodySetup();
    if (!Setup) return false;
    if (Setup->TriMeshGeometries.Num() == 0)
    {
        const TEnumAsByte<ECollisionTraceFlag> Was = Setup->CollisionTraceFlag;
        Setup->CollisionTraceFlag = CTF_UseComplexAsSimple;
        Setup->CreatePhysicsMeshes();
        Setup->CollisionTraceFlag = Was;
    }
    for (const Chaos::FTriangleMeshImplicitObjectPtr& Each : Setup->TriMeshGeometries)
    {
        if (!Each.IsValid()) continue;
        const int First = int(Points.size());
        for (uint32 I = 0; I < Each->Particles().Size(); ++I) { const auto& P = Each->Particles().GetX(int32(I)); Points.push_back({double(P[0]), double(P[1]), double(P[2])}); }
        const auto Take = [&Tris, First](const auto& All) { for (const auto& T : All) for (int32 K = 0; K < 3; ++K) Tris.push_back(First + int(T[K])); };
        if (Each->Elements().RequiresLargeIndices()) Take(Each->Elements().GetLargeIndexBuffer()); else Take(Each->Elements().GetSmallIndexBuffer());
    }
    return Tris.size() >= 12 && Tris.size() < 180000;
}

// Noise that begins anew after Round cells to the side.
float Grid(int32 X, int32 Y, int32 Round, uint32 Seed)
{
    uint32 H = uint32((X % Round + Round) % Round) * 374761393u + uint32(Y) * 668265263u + Seed * 2246822519u;
    H = (H ^ (H >> 13)) * 1274126177u;
    return float((H ^ (H >> 16)) & 0xffffu) / 65535.f;
}
float Noise(float U, float V, int32 Round, uint32 Seed)        // U from 0 to 1 over the picture
{
    const float X = U * Round, Y = V * Round;
    const int32 I = FMath::FloorToInt(X), J = FMath::FloorToInt(Y);
    const float A = FMath::SmoothStep(0.f, 1.f, X - I), B = FMath::SmoothStep(0.f, 1.f, Y - J);
    return FMath::Lerp(FMath::Lerp(Grid(I, J, Round, Seed), Grid(I + 1, J, Round, Seed), A), FMath::Lerp(Grid(I, J + 1, Round, Seed), Grid(I + 1, J + 1, Round, Seed), A), B);
}
float Cloud(float U, float V, int32 Round, uint32 Seed) { return .53f * Noise(U, V, Round, Seed) + .3f * Noise(U, V, Round * 2, Seed + 7) + .17f * Noise(U, V, Round * 4, Seed + 13); }

// Round splashes: above 0 inside one, and the more the nearer its middle. Many: how many of the cells have one.
float Drops(float U, float V, int32 Round, uint32 Seed, float Many)
{
    const float X = U * Round, Y = V * Round;
    const int32 I = FMath::FloorToInt(X), J = FMath::FloorToInt(Y);
    float Best = -1.f;
    for (int32 B = J - 1; B <= J + 1; ++B) for (int32 A = I - 1; A <= I + 1; ++A)
    {
        if (Grid(A, B, Round, Seed) > Many) continue;
        const float Dx = X - A - Grid(A, B, Round, Seed + 1), Dy = (Y - B - Grid(A, B, Round, Seed + 2)) * .8f;
        Best = FMath::Max(Best, .12f + .34f * FMath::Square(Grid(A, B, Round, Seed + 3)) - FMath::Pow(Dx * Dx + Dy * Dy, .5f));
    }
    return Best;
}

// Water gathers in a few breaks along each ledge. These two tileable maps share their U coordinate,
// so a weathered strip on the exposed lip can continue onto the wall in the shade below it.
float SillRun(float U)
{
    return Noise(U, .5f, 90, 51) * .6f + Noise(U, .7f, 37, 53) * .4f;
}

struct FSheet { PalmPicture::FSizes Colour, Normal, Mask, Dust; bool bIs = false; };

// What gathers where a wall meets the ground. It only darkens what is behind it, and white is nothing: the upper half goes from nothing to the wall, the lower half from dark back to nothing.
void PaintDust(FSheet& Into)
{
    constexpr int32 W = 1024, H = 256;
    TArray<FColor> C;
    C.SetNumUninitialized(W * H);
    for (int32 Y = 0; Y < H; ++Y) for (int32 X = 0; X < W; ++X)
    {
        const float U = (X + .5f) / W, V = (Y + .5f) / H;
        FVector3f Is(1.f);
        if (V < .5f)
        {
            const float T = V * 2.f, Cm = (1.f - T) * float(PalmFacade::DustWide);        // how far from the wall
            // Dust and sand lie in the corner, here more and there less, with an edge like a coast.
            const float Reach = 3.f + 13.f * FMath::SmoothStep(.3f, .72f, Cloud(U, .37f, 7, 71)), Edge = Cm + 6.f * (Cloud(U, V * .4f, 26, 73) - .5f);
            const float Lies = 1.f - FMath::SmoothStep(Reach * .35f, Reach, Edge);
            Is *= FMath::Lerp(FVector3f(1.f), FVector3f(.7f, .63f, .54f), Lies * (.5f + .5f * Cloud(U, V * .25f, 60, 75)));
            // Where the water stands longest it is darker.
            const float Damp = FMath::SmoothStep(.5f, .66f, Cloud(U, .81f, 5, 77)) * (1.f - FMath::SmoothStep(4.f, 15.f, Cm + 5.f * (Cloud(U, V * .4f, 18, 79) - .5f)));
            Is *= FMath::Lerp(FVector3f(1.f), FVector3f(.76f, .75f, .74f), Damp);
            // The joint itself, as wide as a finger, filled here and there.
            const float Joint = 1.f - FMath::SmoothStep(.7f + .7f * Noise(U, .5f, 120, 81), 1.5f + .9f * Noise(U, .2f, 90, 83), Cm);
            Is *= FMath::Lerp(FVector3f(1.f), FVector3f(.36f, .34f, .31f), Joint * (.55f + .45f * FMath::SmoothStep(.25f, .5f, Cloud(U, .1f, 22, 85))));
            // Crumbs.
            Is *= 1.f - .5f * FMath::SmoothStep(0.f, .12f, Drops(U, V * .25f * float(PalmFacade::DustWide) / 21.f, 220, 87, .3f * (1.f - Cm / float(PalmFacade::DustWide)))) * Lies;
            Is = FMath::Lerp(FVector3f(1.f), Is, FMath::SmoothStep(0.f, .16f, T));
        }
        else
        {
            const float T = FMath::Clamp((V - .53f) / .44f, 0.f, 1.f), Dark = FMath::Square(1.f - T);
            // Deep contact at the moulding gives way to sparse, warmer mineral trails.
            // Both terms reach zero before the transparent border and disappear together in the mips.
            const float Water = FMath::SmoothStep(.54f, .83f, SillRun(U));
            const float Wash = Water * (1.f - FMath::SmoothStep(.12f, .43f + .46f * Water, T));
            const float Contact = Dark * (.83f + .17f * Noise(U, .3f, 13, 117));
            Is = FMath::Lerp(FVector3f(1.f), FVector3f(.42f, .41f, .43f), Contact);
            Is *= FMath::Lerp(FVector3f(1.f), FVector3f(.86f, .82f, .76f), Wash);
        }
        const FColor Out = FLinearColor(Is.X, Is.Y, Is.Z).ToFColor(true);
        C[Y * W + X] = FColor(Out.R, Out.G, Out.B, 255);
    }
    PalmPicture::Shrink(MoveTemp(C), W, H, PalmPicture::EUse::Colour, Into.Dust);
}

// One picture for all of it. Its upper half is plaster, then comes the foot of a wall from its upper edge to the ground, and below that a sill. See PalmFacadeShape.h for who takes which.
void PaintSheet(FSheet& Into)
{
    PalmCoastSurface::FMaps Scan;
    if (!Scan.Read(TEXT("preconcrete_wall_001"))) return;
    const auto Colours = Scan.Colour.AsBGRA8(), Bumps = Scan.Normal.AsBGRA8(), Arms = Scan.Arm.AsBGRA8();
    double Sum = 0.;
    for (int32 I = 0; I < Colours.Num(); I += 37) Sum += Colours[I].G;
    const float Mean = FMath::Max(1.f, float(Sum * 37. / Colours.Num()));
    TArray<FColor> C, N, M;
    TArray<float> Lost;
    C.SetNumUninitialized(Dots * Dots); N.SetNumUninitialized(Dots * Dots); M.SetNumUninitialized(Dots * Dots); Lost.SetNumZeroed(Dots * Dots);
    constexpr float FootTop = .515f, FootLow = .742f, SillTop = .775f;
    for (int32 Y = 0; Y < Dots; ++Y) for (int32 X = 0; X < Dots; ++X)
    {
        const int32 I = Y * Dots + X;
        const float U = (X + .5f) / Dots, V = (Y + .5f) / Dots;
        const float Grain = FMath::Clamp(Colours[I].G / Mean, .5f, 1.3f);
        FVector3f Is = FVector3f(.93f, .925f, .91f) * FMath::Lerp(1.f, Grain, .38f) * (.93f + .1f * Cloud(U, V, 5, 3));
        float Rough = .8f, Shade = 1.f;
        if (V > FootTop - .004f && V < SillTop - .012f)
        {
            const float T = FMath::Clamp((V - FootTop) / (FootLow - FootTop), 0.f, 1.f);     // 0 at its upper edge, 1 at the ground
            // Where the damp has risen to, with the pale line of salt over it.
            const float Edge = .62f - .62f * (Cloud(U, .3f, 6, 21) - .32f), Damp = FMath::SmoothStep(Edge - .05f, Edge + .09f, T);
            Is *= FMath::Lerp(FVector3f(1.f), FVector3f(.7f, .675f, .62f), Damp * (.75f + .4f * Cloud(U, V, 14, 5)));
            Is *= 1.f - .09f * FMath::Exp(-FMath::Square((T - Edge) / .022f)) * Cloud(U, V, 19, 23);
            Rough -= .1f * Damp;
            // What the rain throws up from the pavement.
            const float Reach = FMath::Pow(T, 1.7f) * (.35f + 1.1f * Cloud(U, .8f, 7, 35));
            const float Spots = FMath::Max(FMath::SmoothStep(0.f, .06f, Drops(U, V * 1.1f, 96, 31, .75f * Reach)), .8f * FMath::SmoothStep(0.f, .1f, Drops(U, V * 1.1f, 190, 33, .9f * Reach)));
            const float Mud = FMath::Min(.62f * Spots + .5f * FMath::SmoothStep(.66f, 1.05f, T + .5f * (Cloud(U, V, 10, 37) - .5f)), .85f);
            Is *= FMath::Lerp(FVector3f(1.f), FVector3f(.56f, .48f, .39f), Mud);
            Rough += .1f * Mud;
            // Paint that is gone, down to the grey plaster.
            const float Off = Cloud(U, V, 11, 41) + .1f * T + .05f * FMath::Exp(-T * 16.f), Bare = FMath::SmoothStep(.725f, .737f, Off + .09f * (Noise(U, V, 60, 43) - .5f));
            Is = FMath::Lerp(Is, FVector3f(.66f, .645f, .61f) * FMath::Lerp(1.f, Grain, .8f) * (1.f - .25f * Damp), Bare);
            Lost[I] = Bare;
            Shade = 1.f - .4f * FMath::SmoothStep(.86f, 1.f, T);
        }
        else if (V >= SillTop - .012f)
        {
            const float Run = SillRun(U);
            Is *= 1.f - .3f * FMath::SmoothStep(.56f, .9f, Run + .2f * (Noise(U, V, 13, 59) - .5f)) * FMath::SmoothStep(.34f, .68f, Cloud(U, V, 12, 55));
            Is *= .95f - .12f * FMath::SmoothStep(.62f, .8f, Cloud(U, V, 8, 57));
            // Paint at the exposed nose comes off in islands. The bare plaster is coarse, the wet runs smoother.
            const float Face = FMath::SmoothStep(.84f, .87f, V) * (1.f - FMath::SmoothStep(.91f, .946f, V));
            const float Wear = Face * FMath::SmoothStep(.645f, .775f, .55f * Run + .45f * Noise(U, V, 74, 101) + .22f * (1.f - Grain));
            const float WetRun = Face * FMath::SmoothStep(.55f, .82f, Run) * (1.f - Wear);
            Is = FMath::Lerp(Is, FVector3f(.67f, .64f, .575f) * Grain, Wear);
            Lost[I] = .65f * Wear;
            Rough += .105f * Wear - .16f * WetRun;
            Shade = .72f + .28f * FMath::SmoothStep(SillTop, SillTop + .06f, V);
        }
        else
        {
            const float Off = Cloud(U, V, 13, 61) + .09f * (Noise(U, V, 60, 65) - .5f), Bare = FMath::SmoothStep(.765f, .777f, Off);
            Is = FMath::Lerp(Is, FVector3f(.66f, .64f, .6f) * FMath::Lerp(1.f, Grain, .7f), Bare);
            Is *= 1.f - .1f * FMath::SmoothStep(.5f, .8f, Cloud(U, V, 17, 63));
            Lost[I] = Bare;
        }
        const FLinearColor Out(FMath::Clamp(Is.X, .02f, .96f), FMath::Clamp(Is.Y, .02f, .96f), FMath::Clamp(Is.Z, .02f, .96f));
        C[I] = FColor(PalmCoastSurface::Byte(Out.R * 255.f), PalmCoastSurface::Byte(Out.G * 255.f), PalmCoastSurface::Byte(Out.B * 255.f));
        // Metal, occlusion, nothing, gloss: what the paint of the city reads.
        M[I] = FColor(0, PalmCoastSurface::Byte(Shade * Arms[I].R), 0, PalmCoastSurface::Byte(255.f * (1.f - FMath::Clamp(Rough + .12f * (1.f - Grain), .45f, .97f))));
    }
    for (int32 Y = 0; Y < Dots; ++Y) for (int32 X = 0; X < Dots; ++X)
    {
        const int32 I = Y * Dots + X, R = Y * Dots + (X + 1) % Dots, L = Y * Dots + (X + Dots - 1) % Dots, D = FMath::Min(Y + 1, Dots - 1) * Dots + X, U = FMath::Max(Y - 1, 0) * Dots + X;
        FVector3f Is((Bumps[I].R / 127.5f - 1.f) * .8f + .7f * (Lost[R] - Lost[L]), (Bumps[I].G / 127.5f - 1.f) * .8f + .7f * (Lost[D] - Lost[U]), 1.f);
        Is.Normalize();
        N[I] = FColor(PalmCoastSurface::Byte(Is.X * 127.5f + 127.5f), PalmCoastSurface::Byte(Is.Y * 127.5f + 127.5f), PalmCoastSurface::Byte(Is.Z * 127.5f + 127.5f));
    }
    PalmPicture::Shrink(MoveTemp(C), Dots, Dots, PalmPicture::EUse::Colour, Into.Colour);
    PalmPicture::Shrink(MoveTemp(N), Dots, Dots, PalmPicture::EUse::Data, Into.Normal);
    PalmPicture::Shrink(MoveTemp(M), Dots, Dots, PalmPicture::EUse::Data, Into.Mask);
    PaintDust(Into);
    Into.bIs = true;
}

// The parts of a house: 0 what stands on the ground, 1 its mouldings, 2 the dust before it. Places are from Middle.
FPalmCast Pour(const PalmFacade::FShape (&Of)[SlotCount], const FVector& Middle)
{
    FPalmCast Cast;
    FMeshDescription& Mesh = *(Cast.Shape = MakeShared<FMeshDescription>());
    FStaticMeshAttributes Has(Mesh);
    Has.Register();
    auto Uvs = Has.GetVertexInstanceUVs();
    Uvs.SetNumChannels(1);
    int32 Many = 0;
    for (const PalmFacade::FShape& Each : Of) Many += int32(Each.Corners.size());
    Mesh.ReserveNewVertices(Many); Mesh.ReserveNewVertexInstances(Many); Mesh.ReserveNewTriangles(Many / 3);
    auto Where = Has.GetVertexPositions();
    auto Normals = Has.GetVertexInstanceNormals();
    auto Tangents = Has.GetVertexInstanceTangents();
    auto Signs = Has.GetVertexInstanceBinormalSigns();
    auto Colours = Has.GetVertexInstanceColors();
    for (int32 Slot = 0; Slot < SlotCount; ++Slot)
    {
        const auto& All = Of[Slot].Corners;
        if (All.empty()) continue;
        const FPolygonGroupID Group = Mesh.CreatePolygonGroup();
        Has.GetPolygonGroupMaterialSlotNames()[Group] = FName(*FString::Printf(TEXT("S%d"), Slot));
        Cast.Slots.Add(Slot);
        for (size_t I = 0; I + 2 < All.size(); I += 3)
        {
            // Which way the picture lies on it.
            const FVector P0 = From(All[I].P), E1 = From(All[I + 1].P) - P0, E2 = From(All[I + 2].P) - P0;
            const double U1 = All[I + 1].U - All[I].U, U2 = All[I + 2].U - All[I].U, V1 = All[I + 1].V - All[I].V, V2 = All[I + 2].V - All[I].V, Turn = U1 * V2 - U2 * V1;
            FVector Side = From(All[I].T), Down = FVector::ZeroVector;
            if (FMath::Abs(Turn) > 1.e-9) { Side = (E1 * V2 - E2 * V1) / Turn; Down = (E2 * U1 - E1 * U2) / Turn; }
            FVertexInstanceID Three[3];
            for (int32 K = 0; K < 3; ++K)
            {
                const PalmFacade::FShape::FCorner& Is = All[I + K];
                const FVertexID Id = Mesh.CreateVertex();
                Where[Id] = FVector3f(From(Is.P) - Middle);
                const FVertexInstanceID V = Three[K] = Mesh.CreateVertexInstance(Id);
                const FVector N = From(Is.N).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector), T = (Side - N * (Side | N)).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
                Normals[V] = FVector3f(N);
                Tangents[V] = FVector3f(T);
                Signs[V] = ((N ^ T) | Down) < 0. ? -1.f : 1.f;
                Uvs.Set(V, 0, FVector2f(float(Is.U), float(Is.V)));
                Colours[V] = FVector4f(1.f, 1.f, 1.f, 1.f);
            }
            Mesh.CreateTriangle(Group, MakeArrayView(Three));
            ++Cast.Tris;
        }
    }
    return Cast;
}
}

struct UPalmFacadeTrim::FWork
{
    FSheet Sheet;
    struct FPiece { TWeakObjectPtr<UStaticMeshComponent> Part; FTransform At; int32 Shape = 0; FLinearColor Colour; FHouse House; };
    /** What was read out of one shape of the map. */
    struct FKind { TWeakObjectPtr<UStaticMesh> Mesh; bool bWall = false, bPost = false, bLow = false; std::vector<PalmFacade::FHole> Holes, Round; PalmFacade::FBow Bow; std::vector<PalmFacade::FFoot> Feet; std::vector<PalmFacade::FRim> Rims; std::vector<PalmFacade::FVec> Outline; bool bFoot = true, bHead = true; };
    struct FOpen { FVector At, Right, Out, Middle; double W = 0., H = 0., Radius = 0.; bool bGoesLeft = false, bGoesRight = false, bFoot = false, bGone = false; int32 Piece = 0; };
    struct FPostAt { TArray<FVector> Outline; double Low = 0., High = 0.; bool bFoot = true, bHead = true; FLinearColor Colour; FHouse House; bool bOurs = false; TWeakObjectPtr<UStaticMeshComponent> Part; int32 Owner = 0; };
    struct FFootAt { FVector A, B, Out; FLinearColor Colour; FHouse House; bool bOurs = false; TWeakObjectPtr<UStaticMeshComponent> Part; int32 Owner = 0; };
    struct FRimAt { TArray<FVector> At, Looks; bool bRing = false, bLow = false, bAlone = false; FLinearColor Colour; FHouse House; TWeakObjectPtr<UStaticMeshComponent> Part; };
    struct FBlock { FTransform At; FVector Half; };
    struct FGroup;
    /** A stretch of skirting that has been felt, from left to right. Lies: whether there is level ground before a side, for the dust. */
    struct FStretch
    {
        std::vector<PalmFacade::FVec> Way, Sides;
        std::vector<uint8> Lies;
        FGroup* Group = nullptr;
        double High = SkirtHigh, Proud = SkirtProud, Past = 0.;
        bool bRing = false, bOutLeft = false, bOutRight = false, bGone = false;     // bOut: the wall ends there with a corner
    };
    struct FDisc { FVector At, Axis; double R = 0., Half = 0.; };
    struct FGroup { FLinearColor Colour; FHouse House; FBox Box = FBox(ForceInit); PalmFacade::FShape Shape[SlotCount]; bool bOurs = false; float Shade = .84f; };
    TArray<FPiece> Pieces;
    TArray<FKind> Kinds;
    TMap<TWeakObjectPtr<UStaticMesh>, int32> KindOf;
    TArray<FOpen> Opens;
    TArray<FPostAt> Posts;
    TArray<FFootAt> Feet;
    TArray<FRimAt> Rims;
    TArray<FStretch> Stretches;
    TArray<FBlock> Blocks;                      // our own boxes
    TMultiMap<int32, int32> Near;               // which of them stand in a stretch of the avenue
    TArray<FDisc> Discs;
    TSet<int32> Taken;                          // what has got the foot of a post, and needs no skirting
    TArray<TUniquePtr<FGroup>> Groups;
    int32 Asked = 0, Readable = 0, Windows = 0, Round = 0, PostsUp = 0, FeetUp = 0, RimsUp = 0, BendsUp = 0, Reveals = 0, Bowed = 0, Skipped = 0, Over = 0, Before = 0, Uneven = 0, Tris = 0;
    double FootLong = 0., RimLong = 0.;
    UMaterialInterface* Dirt = nullptr;         // it is baked, and kept by Kept

    FGroup& Of(const FLinearColor& Colour, const FHouse& House, const FVector& At, bool bOurs, float Shade = .84f)
    {
        for (const TUniquePtr<FGroup>& Each : Groups)
            if (Each->bOurs == bOurs && Each->Shade == Shade && Each->Colour.Equals(Colour, .012f) && Each->Box.ExpandBy(700.).IsInsideOrOn(At) && FMath::Max(Each->Box.Max.Y, At.Y) - FMath::Min(Each->Box.Min.Y, At.Y) < 6500.) { Each->Box += At; return *Each; }
        FGroup& Made = *Groups.Add_GetRef(MakeUnique<FGroup>());
        Made.Colour = Colour; Made.House = House; Made.bOurs = bOurs; Made.Shade = Shade; Made.Box += At;
        return Made;
    }
};

const UMaterialInterface* UPalmFacadeTrim::FHouse::Get() const { return Part.IsValid() ? Part->GetMaterial(Slot) : nullptr; }

void UPalmFacadeTrim::Deinitialize()
{
    if (Painting.IsValid()) Painting.Wait();
    Holder = nullptr;       // it goes with the world
    Super::Deinitialize();
}

void UPalmFacadeTrim::Clear()
{
    if (Painting.IsValid()) Painting.Wait();
    Painting = TFuture<void>();
    if (IsValid(Holder)) Holder->Destroy();
    Holder = nullptr;
    OnOurs.Reset(); Kept.Reset(); Skins.Reset(); Dust = nullptr; Under.Reset(); Ours.Reset(); Work.Reset();
    bHadOurs = false;
    Stage = EStage::Waits;
    Next = LevelNow = Waited = Parts = Ticks = 0;
    WetShown = 0.f; bOursShown = true; Seconds = 0.;
}

// Chairs, umbrellas, posts of lamps and hedges are looked through, unless bAll: then whatever is seen counts.
bool UPalmFacadeTrim::Ray(FHitResult& Hit, const FVector& A, const FVector& B, bool bAll) const
{
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmFacadeTrim), true);
    for (int32 K = 0; K < 10; ++K)
    {
        if (!GetWorld()->LineTraceSingleByObjectType(Hit, A, B, FCollisionObjectQueryParams(ECC_WorldStatic), Query)) return false;
        const UStaticMeshComponent* const Part = Cast<UStaticMeshComponent>(Hit.GetComponent());
        if (Part && Part->IsVisible() && Part->GetStaticMesh())
        {
            FVector Scale = Part->GetComponentScale();
            if (const UInstancedStaticMeshComponent* const Many = Cast<UInstancedStaticMeshComponent>(Part)) { FTransform At; if (Many->GetInstanceTransform(Hit.Item, At, true)) Scale = At.GetScale3D(); }
            const FVector E = Part->GetStaticMesh()->GetBounds().BoxExtent * Scale.GetAbs();
            // Of our own boxes every one that is no knick-knack is a wall, a post or a step.
            if (bAll || (Part->GetStaticMesh()->GetFName() == TEXT("Cube") && E.GetMax() >= 20.) || (FMath::Max(E.X, E.Y) >= 45. && (FMath::Min3(E.X, E.Y, E.Z) <= 46. || E.Z > 250.)) || E.Z > 120.) return true;
        }
        if (!Hit.GetComponent()) return false;
        Query.AddIgnoredComponent(Hit.GetComponent());
    }
    return false;
}

bool UPalmFacadeTrim::Covered(const FVector& A, const FVector& B) const
{
    for (int32 K = FMath::FloorToInt32(FMath::Min(A.Y, B.Y) / 400.); K <= FMath::FloorToInt32(FMath::Max(A.Y, B.Y) / 400.); ++K) for (auto It = Work->Near.CreateConstKeyIterator(K); It; ++It)
    {
        const FWork::FBlock& Is = Work->Blocks[It.Value()];
        const FVector P = Is.At.InverseTransformPosition(A), Q = Is.At.InverseTransformPosition(B);
        if (FMath::LineBoxIntersection(FBox(-Is.Half, Is.Half), P, Q, Q - P)) return true;
    }
    return false;
}

bool UPalmFacadeTrim::Gather()
{
    UWorld* const World = GetWorld();
    FWork& W = *Work;
    if (LevelNow >= World->GetNumLevels()) return true;
    const ULevel* const Level = World->GetLevel(LevelNow);
    if (!Level || Next >= Level->Actors.Num()) { ++LevelNow; Next = 0; return false; }
    TInlineComponentArray<UStaticMeshComponent*> Found;
    TArray<FTransform> Places;
    for (int32 Left = 160; Left > 0 && Next < Level->Actors.Num(); --Left)
    {
        const AActor* const Actor = Level->Actors[Next++];
        if (!IsValid(Actor) || Actor == Holder) continue;
        Found.Reset();
        Actor->GetComponents(Found);
        // Our own shapes hang on plain actors that no level brought along.
        bool bOurs = false;
        if (Actor->GetClass() == AActor::StaticClass() && !Actor->HasAnyFlags(RF_WasLoaded))
        {
            for (const UStaticMeshComponent* const Part : Found) { const UMaterialInterface* const Paint = Part ? Part->GetMaterial(0) : nullptr; if (Paint && Cast<UPalmMapBeachOursShapes>(Paint->GetOuter())) { bOurs = true; break; } }
            if (!bOurs) continue;
        }
        for (UStaticMeshComponent* const Part : Found)
        {
            UStaticMesh* const Mesh = Part ? Part->GetStaticMesh() : nullptr;
            if (!Mesh || !Part->IsRegistered() || !Part->IsVisible()) continue;
            Places.Reset();
            if (const UInstancedStaticMeshComponent* const Many = Cast<UInstancedStaticMeshComponent>(Part)) { for (int32 I = 0; I < Many->GetInstanceCount(); ++I) { FTransform At; if (Many->GetInstanceTransform(I, At, true)) Places.Add(At); } }
            else Places.Add(Part->GetComponentTransform());
            const auto bIn = [](const FVector& At) { return At.X > Deepest && At.X < Pavement && At.Y > AvenueFrom && At.Y < AvenueTo; };
            if (bOurs)
            {
                Ours = Part; bHadOurs = true;
                const bool bCube = Mesh->GetFName() == TEXT("Cube"), bDisc = Mesh->GetFName() == TEXT("Cylinder");
                if (!bCube && !bDisc) continue;
                const FHouse House{Part, 0};
                for (const FTransform& At : Places)
                {
                    if (!bIn(At.GetLocation())) continue;
                    const FVector Size = At.GetScale3D().GetAbs() * 100.;
                    const FVector Up = At.GetUnitAxis(EAxis::Z);
                    if (bDisc)
                    {
                        if (Size.X > 60. && Size.X < 300. && FMath::IsNearlyEqual(Size.X, Size.Y, 1.) && Size.Z < 9. && FMath::Abs(Up.Z) < .05) W.Discs.Add({At.GetLocation(), Up, Size.X * .5, Size.Z * .5});
                        continue;
                    }
                    const int32 Block = W.Blocks.Add({At, FVector(50.)});
                    const FBox Is = FBox(FVector(-50.), FVector(50.)).TransformBy(At);
                    for (int32 K = FMath::FloorToInt32(Is.Min.Y / 400.); K <= FMath::FloorToInt32(Is.Max.Y / 400.); ++K) W.Near.Add(K, Block);
                    // Upright, on the ground or nearly, and as high as somebody: a post or a wall.
                    if (Up.Z < .999 || Size.Z < 150. || Is.Min.Z > 130.) continue;
                    const FVector X = At.GetUnitAxis(EAxis::X) * Size.X * .5, Y = At.GetUnitAxis(EAxis::Y) * Size.Y * .5, Mid = At.GetLocation();
                    const FLinearColor Tone = Colour(Part->GetMaterial(0));
                    if (Size.X >= 22. && Size.X <= 115. && Size.Y >= 22. && Size.Y <= 115. && Size.Z >= 230.)
                    {
                        FWork::FPostAt& Post = W.Posts.AddDefaulted_GetRef();
                        Post.Outline = {Mid - X - Y, Mid + X - Y, Mid + X + Y, Mid - X + Y};
                        Post.Low = Is.Min.Z; Post.High = Is.Max.Z; Post.Colour = Tone; Post.House = House; Post.bOurs = true; Post.Owner = -1 - Block;
                    }
                    for (int32 K = 0; K < 4; ++K)
                    {
                        const FVector Out = (K & 1 ? Y : X) * (K & 2 ? -1. : 1.), Way = Out.GetSafeNormal() ^ FVector::UpVector, Half = Way * (K & 1 ? Size.X : Size.Y) * .5;
                        if (Half.SizeSquared() < 120.) continue;
                        FVector Foot = Mid + Out; Foot.Z = Is.Min.Z;
                        W.Feet.Add({Foot - Half, Foot + Half, Out.GetSafeNormal(), Tone, House, true, nullptr, -1 - Block});
                    }
                }
                continue;
            }
            const FVector E = Mesh->GetBounds().BoxExtent;
            if (E.Z < 20. || E.GetMax() > 900.) continue;
            const UMaterialInterface* Wall = nullptr;
            const UMaterialInterface* Trim = nullptr;
            const UMaterialInterface* Low = nullptr;
            int32 WallSlot = 0, TrimAt = 0, LowSlot = 0;
            for (int32 K = 0; K < Part->GetNumMaterials(); ++K)
            {
                const UMaterialInterface* const Paint = Part->GetMaterial(K);
                if (!Wall && Named(Paint, WallWords)) { Wall = Paint; WallSlot = K; }
                if (!Trim && Named(Paint, TrimWords)) { Trim = Paint; TrimAt = K; }
                if (!Low && Named(Paint, LowWords)) { Low = Paint; LowSlot = K; }
            }
            // A thin wall that stands by itself.
            if (!Wall && Low && (W.Asked & 64) && E.Z <= 130.)
            {
                for (const FTransform& At : Places)
                {
                    if (!bIn(At.GetLocation()) || At.GetUnitAxis(EAxis::Z).Z < .999) continue;
                    int32* Kind = W.KindOf.Find(Mesh);
                    if (!Kind)
                    {
                        Kind = &W.KindOf.Add(Mesh, W.Kinds.Num());
                        FWork::FKind& New = W.Kinds.AddDefaulted_GetRef();
                        New.Mesh = Mesh; New.bLow = true;
                    }
                    W.Pieces.Add({Part, At, *Kind, Colour(Low), {Part, LowSlot}});
                }
                continue;
            }
            if (E.Z < 60.) continue;
            const bool bPost = E.X >= 11. && E.X <= 58. && E.Y >= 11. && E.Y <= 58. && E.Z >= 115.;
            if (!Wall && !(Trim && bPost)) continue;
            for (const FTransform& At : Places)
            {
                if (!bIn(At.GetLocation()) || At.GetUnitAxis(EAxis::Z).Z < .999) continue;
                int32* Kind = W.KindOf.Find(Mesh);
                if (!Kind)
                {
                    Kind = &W.KindOf.Add(Mesh, W.Kinds.Num());
                    FWork::FKind& New = W.Kinds.AddDefaulted_GetRef();
                    New.Mesh = Mesh; New.bPost = bPost;
                }
                W.Kinds[*Kind].bWall |= Wall != nullptr;
                W.Pieces.Add({Part, At, *Kind, Colour(Wall ? Wall : Trim), {Part, Wall ? WallSlot : TrimAt}});
            }
        }
    }
    return false;
}

bool UPalmFacadeTrim::Read()
{
    FWork& W = *Work;
    if (Next < W.Kinds.Num())
    {
        FWork::FKind& Kind = W.Kinds[Next++];
        std::vector<PalmFacade::FVec> Points;
        std::vector<int> Tris;
        UStaticMesh* const Mesh = Kind.Mesh.Get();
        if (!Mesh || !Shape(*Mesh, Points, Tris)) return false;
        ++W.Readable;
        if (Kind.bPost)
        {
            const FVector Size = Mesh->GetBounds().BoxExtent * 2.;
            Kind.Outline = PalmFacade::Section(Points, Tris);
            Kind.bFoot = !PalmFacade::Wider(Points, Tris, Kind.Outline, 12. / Size.Z);
            Kind.bHead = !PalmFacade::Wider(Points, Tris, Kind.Outline, 1. - 9. / Size.Z);
        }
        if (Kind.bWall) Kind.Holes = PalmFacade::Holes(Points, Tris, &Kind.Feet);
        if (Kind.bLow) Kind.Rims = PalmFacade::Rims(Points, Tris);
        else if (Kind.bWall && (W.Asked & 32))
        {
            // The outer side of a round front is the one that stands out farthest; the other one looks into the room.
            double Most = 0.;
            for (PalmFacade::FRim& Rim : PalmFacade::Rims(Points, Tris)) if (Rim.Bend > 20. && Rim.Radius > 60.) { Most = FMath::Max(Most, Rim.Radius); Kind.Rims.push_back(MoveTemp(Rim)); }
            std::erase_if(Kind.Rims, [Most](const PalmFacade::FRim& Rim) { return Rim.Radius < Most * .97; });
            // The flat sides beside the bend go with it.
            std::erase_if(Kind.Feet, [&Kind](const PalmFacade::FFoot& Foot)
            {
                const PalmFacade::FVec Mid = Foot.Axis == 0 ? PalmFacade::FVec{Foot.D, (Foot.U0 + Foot.U1) * .5, Foot.Z} : PalmFacade::FVec{(Foot.U0 + Foot.U1) * .5, Foot.D, Foot.Z}, Out = Foot.Axis == 0 ? PalmFacade::FVec{double(Foot.Side), 0., 0.} : PalmFacade::FVec{0., double(Foot.Side), 0.};
                for (const PalmFacade::FRim& Rim : Kind.Rims) if (Rim.Has(Mid, Out)) return true;
                return false;
            });
            // Its openings are read off it laid flat.
            for (const PalmFacade::FRim& Rim : Kind.Rims) if (PalmFacade::Bow(Rim, Kind.Bow)) { Kind.Round = PalmFacade::Holes(PalmFacade::Unroll(Points, Kind.Bow), Tris); break; }
        }
        return false;
    }
    // Every piece says where its openings and its foot are.
    for (int32 I = 0; I < W.Pieces.Num(); ++I)
    {
        const FWork::FPiece& Piece = W.Pieces[I];
        const FWork::FKind& Kind = W.Kinds[Piece.Shape];
        const auto Place = [&](int Axis, double D, double U, double Z) { return Piece.At.TransformPosition(Axis == 0 ? FVector(D, U, Z) : FVector(U, D, Z)); };
        const auto Looks = [&](int Axis, int Side) { return Piece.At.TransformVector(Axis == 0 ? FVector(Side, 0., 0.) : FVector(0., Side, 0.)).GetSafeNormal(); };
        if (Kind.bPost && Kind.Outline.size() >= 3)
        {
            FWork::FPostAt& Post = W.Posts.AddDefaulted_GetRef();
            for (const PalmFacade::FVec& P : Kind.Outline) Post.Outline.Add(Piece.At.TransformPosition(From(P)));
            double Turn = 0.;
            for (int32 K = 0; K < Post.Outline.Num(); ++K) { const FVector &A = Post.Outline[K], &B = Post.Outline[(K + 1) % Post.Outline.Num()]; Turn += A.X * B.Y - A.Y * B.X; }
            if (Turn < 0.) Algo::Reverse(Post.Outline);
            const FBox Is = Kind.Mesh.IsValid() ? Kind.Mesh->GetBoundingBox().TransformBy(Piece.At) : FBox(Post.Outline);
            Post.Low = Is.Min.Z; Post.High = Is.Max.Z; Post.Colour = Piece.Colour; Post.House = Piece.House; Post.Part = Piece.Part; Post.Owner = I; Post.bFoot = Kind.bFoot; Post.bHead = Kind.bHead;
        }
        for (const PalmFacade::FHole& Hole : Kind.Holes)
        {
            const FVector A = Place(Hole.Axis, Hole.D, Hole.U0, Hole.Z0), B = Place(Hole.Axis, Hole.D, Hole.U1, Hole.Z0), Top = Place(Hole.Axis, Hole.D, Hole.U0, Hole.Z1);
            FWork::FOpen Is;
            Is.Out = Looks(Hole.Axis, Hole.Side); Is.Right = Is.Out ^ FVector::UpVector;
            Is.At = (A + B) * .5; Is.W = (B - A).Size(); Is.H = Top.Z - A.Z; Is.bFoot = Hole.bFoot; Is.Piece = I;
            const bool bAs = ((B - A) | Is.Right) > 0.;
            Is.bGoesLeft = bAs ? Hole.bLow : Hole.bHigh; Is.bGoesRight = bAs ? Hole.bHigh : Hole.bLow;
            if (Is.H > 30. && !W.Opens.ContainsByPredicate([&](const FWork::FOpen& O) { return O.At.Equals(Is.At, 4.) && FMath::Abs(O.W - Is.W) < 6.; })) W.Opens.Add(Is);
        }
        if (Piece.At.GetScale3D().GetAbs().Equals(FVector::OneVector, .02)) for (const PalmFacade::FHole& Hole : Kind.Round)
        {
            if (Hole.Axis != 0 || Hole.Side < 0 || FMath::Abs(Hole.D) > 3.) continue;
            FWork::FOpen Is;
            Is.At = Piece.At.TransformPosition(From(Kind.Bow.To(-(Hole.U0 + Hole.U1) * .5, Hole.Z0, Hole.D)));
            Is.Middle = Piece.At.TransformPosition(From(Kind.Bow.Middle)); Is.Middle.Z = Is.At.Z;
            Is.Out = (Is.At - Is.Middle).GetSafeNormal2D(); Is.Right = Is.Out ^ FVector::UpVector; Is.Radius = Kind.Bow.Radius + Hole.D;
            Is.W = Hole.U1 - Hole.U0; Is.H = Hole.Z1 - Hole.Z0; Is.bFoot = Hole.bFoot; Is.Piece = I;
            if (Is.H > 30. && !W.Opens.ContainsByPredicate([&](const FWork::FOpen& O) { return O.At.Equals(Is.At, 4.) && FMath::Abs(O.W - Is.W) < 6.; })) W.Opens.Add(Is);
        }
        for (const PalmFacade::FFoot& Foot : Kind.Feet)
        {
            FVector A = Place(Foot.Axis, Foot.D, Foot.U0, Foot.Z), B = Place(Foot.Axis, Foot.D, Foot.U1, Foot.Z);
            const FVector Out = Looks(Foot.Axis, Foot.Side);
            if (((B - A) | (Out ^ FVector::UpVector)) < 0.) Swap(A, B);
            W.Feet.Add({A, B, Out, Piece.Colour, Piece.House, false, Piece.Part, I});
        }
        for (const PalmFacade::FRim& Rim : Kind.Rims)
        {
            if (std::abs(Rim.Bend) > 12. && !(W.Asked & 32)) continue;
            FWork::FRimAt& Is = W.Rims.AddDefaulted_GetRef();
            for (const PalmFacade::FVec& P : Rim.At) Is.At.Add(Piece.At.TransformPosition(From(P)));
            // Seen in a mirror, left and right change places.
            if (Piece.At.GetDeterminant() < 0.) Algo::Reverse(Is.At);
            for (size_t K = 0; K < Rim.Sides(); ++K) Is.Looks.Add((FVector::UpVector ^ (Is.At[int32((K + 1) % Rim.At.size())] - Is.At[int32(K)])).GetSafeNormal2D());
            Is.bRing = Rim.bRing; Is.bLow = Kind.bLow && Kind.Mesh.IsValid() && Kind.Mesh->GetBounds().BoxExtent.Z * Piece.At.GetScale3D().Z < 45.; Is.bAlone = Kind.bLow; Is.Colour = Piece.Colour; Is.House = Piece.House; Is.Part = Piece.Part;
        }
    }
    return true;
}

void UPalmFacadeTrim::Join()
{
    TArray<FWork::FOpen>& All = Work->Opens;
    for (bool bAgain = true; bAgain;)
    {
        bAgain = false;
        for (int32 I = 0; I < All.Num(); ++I)
        {
            if (All[I].bGone || !All[I].bGoesRight) continue;
            for (int32 K = 0; K < All.Num(); ++K)
            {
                FWork::FOpen &A = All[I], &B = All[K];
                if (K == I || B.bGone || A.Radius > 0. || B.Radius > 0. || !B.bGoesLeft || (A.Out | B.Out) < .999 || FMath::Abs((B.At - A.At) | A.Out) > 1.5 || FMath::Abs(B.At.Z - A.At.Z) > 3. || FMath::Abs(B.H - A.H) > 3. || A.W + B.W > 1400.) continue;
                const FVector End = A.At + A.Right * A.W * .5, Begin = B.At - B.Right * B.W * .5;
                if (FVector::Dist2D(End, Begin) > 3.) continue;
                A.At = (A.At - A.Right * A.W * .5 + B.At + B.Right * B.W * .5) * .5;
                A.W += B.W; A.bGoesRight = B.bGoesRight; A.bFoot |= B.bFoot; B.bGone = true;
                bAgain = true;
                break;
            }
        }
    }
}

void UPalmFacadeTrim::Rounds()
{
    FWork& W = *Work;
    for (const FWork::FDisc& Pane : W.Discs)
    {
        // The pane is the smallest of those that lie on one another, and the ring the largest.
        const FWork::FDisc* Ring = nullptr;
        bool bSmaller = false;
        for (const FWork::FDisc& Each : W.Discs)
        {
            if (&Each == &Pane || FMath::Abs(Each.Axis | Pane.Axis) < .999) continue;
            const FVector To_ = Each.At - Pane.At;
            const double Along = To_ | Pane.Axis;
            if (FMath::Abs(Along) > 14. || (To_ - Pane.Axis * Along).SizeSquared() > 4.) continue;
            if (Each.R < Pane.R - 1.) bSmaller = true;
            else if (Each.R > Pane.R + 5. && Each.R < Pane.R + 45. && (!Ring || Each.R > Ring->R)) Ring = &Each;
        }
        if (bSmaller || !Ring) continue;
        const double Proud = (Pane.At - Ring->At) | Pane.Axis;
        if (FMath::Abs(Proud) < .4) { ++W.Skipped; ++W.Uneven; continue; }
        const FVector Out = Pane.Axis * (Proud > 0. ? 1. : -1.);
        PalmFacade::FSpot Is;
        const FVector At = Ring->At - Out * Ring->Half;
        Is.At = To(At); Is.Out = To(Out); Is.Right = To(Out ^ FVector::UpVector);
        FWork::FGroup& Group = W.Of(FLinearColor::White, {}, At, true);
        const double Glass = ((Pane.At - At) | Out) + Pane.Half;
        PalmFacade::Porthole(Group.Shape[TrimSlot], Is, Pane.R, Ring->R, Glass, FMath::Fmod(FMath::Abs(At.Y * 1.7 + At.Z), 512.), W.Asked & 512 ? 2.2 : 8.5);
        if (W.Dirt && (W.Asked & 256)) PalmFacade::PortholeShade(Group.Shape[DustSlot], Is, Pane.R, Ring->R, Glass);
        ++W.Round;
    }
}

bool UPalmFacadeTrim::Window(int32 I)
{
    FWork& W = *Work;
    const FWork::FOpen& Is = W.Opens[I];
    if (Is.bGone || Is.Out.X < -.3) return true;
    const auto No = [&](int32& Why) { ++Why; ++W.Skipped; return false; };
    const bool bRound = Is.Radius > 0.;
    const auto At = [&](double R, double U, double O)
    {
        if (!bRound) return Is.At + Is.Right * R + FVector::UpVector * U + Is.Out * O;
        const double A = R / Is.Radius;
        return Is.Middle + (Is.Out * FMath::Cos(A) + Is.Right * FMath::Sin(A)) * (Is.Radius + O) + FVector::UpVector * U;
    };
    const auto Proud = [&](const FVector& P) { return bRound ? FVector::Dist2D(P, Is.Middle) - Is.Radius : (P - Is.At) | Is.Out; };
    const double Half = Is.W * .5;
    // One of our own walls before it, or something that hangs or stands close.
    for (const double R : {-Half + 12., 0., Half - 12.}) for (const double U : {8., Is.H * .5, Is.H + 8.}) if (Covered(At(R, U, 150.), At(R, U, 1.))) return No(W.Over);
    FHitResult Hit;
    for (const double R : {-Half + 15., 0., Half - 15.}) if (Ray(Hit, At(R, Is.H * .5, 34.), At(R, Is.H * .5, 3.), true) || Ray(Hit, At(R, Is.H - 12., 34.), At(R, Is.H - 12., 3.), true)) return No(W.Before);
    // -1: nothing there, 0: another height than the wall, 1: the wall.
    const auto Feel = [&](double R, double U, double Most) { if (!Ray(Hit, At(R, U, 30.), At(R, U, -5.), true)) return -1; const double O = Proud(Hit.ImpactPoint); return O > -1.4 && O < Most ? 1 : 0; };
    int32 Top = 0, Low = 0;
    constexpr int32 Tries = 4;
    for (int32 K = 0; K < Tries; ++K) { const double R = FMath::Lerp(-Half + 9., Half - 9., K / double(Tries - 1)); Top += Feel(R, Is.H + 8., 1.4) == 1; if (!Is.bFoot) Low += Feel(R, -5., 5.5) == 1; }
    if (Top < Tries || (!Is.bFoot && Low < Tries)) return No(W.Uneven);
    PalmFacade::FCasing How;
    How.W = Is.W; How.H = Is.H; How.bSill = !Is.bFoot;
    for (const double Hand : {-1., 1.})
    {
        const int32 A = Feel(Hand * (Half + 7.), Is.H * .3, 1.4), B = Feel(Hand * (Half + 7.), Is.H * .75, 1.4);
        if (A == 0 || B == 0 || A != B) return No(W.Uneven);
        (Hand < 0. ? How.bLeft : How.bRight) = A == 1;
    }
    // On the ground floor signs and awnings begin right above it.
    FHitResult Ground;
    const bool bUpstairs = !Ray(Ground, At(0., 20., 40.), At(0., -260., 40.), false) || Is.At.Z - Ground.ImpactPoint.Z > 240.;
    How.bHood = bUpstairs && Is.W < 330. && Is.H > 110. && Feel(0., Is.H + 18., 1.4) == 1;
    How.Size = bUpstairs ? 1. : .8;
    How.Past = FMath::Fmod(FMath::Abs((Is.At | Is.Right) + Is.At.Z * 1.3), 1024.);
    const FWork::FPiece& Piece = W.Pieces[Is.Piece];
    FWork::FGroup& Group = W.Of(Piece.Colour, Piece.House, Is.At, false);
    const PalmFacade::FSpot Spot{To(Is.At), To(Is.Right), To(Is.Out)}, Flat{{0., 0., 0.}, {0., -1., 0.}, {1., 0., 0.}};
    const auto Lay = [&](int32 Slot, const auto& Draw)
    {
        if (!bRound) { Draw(Group.Shape[Slot], Spot); return; }
        PalmFacade::FShape Drawn;
        Draw(Drawn, Flat);
        PalmFacade::Roll(Group.Shape[Slot], Drawn, Spot, Is.Radius);
    };
    Lay(TrimSlot, [&How](PalmFacade::FShape& On, const PalmFacade::FSpot& By) { PalmFacade::Casing(On, By, How); });
    if (W.Dirt && (W.Asked & 256))
    {
        // How deep its frame stands behind the wall: what the middle one of five places near its edge says.
        double Deep[5];
        int32 Many = 0;
        const FVector2D Places[] = {{-Half + 6., Is.H * .5}, {Half - 6., Is.H * .5}, {0., Is.H - 7.}, {-Half + 6., Is.H * .75}, {Half - 6., Is.H * .75}};
        for (const FVector2D& P : Places) if (Ray(Hit, At(P.X, P.Y, 3.), At(P.X, P.Y, -42.), true)) Deep[Many++] = -Proud(Hit.ImpactPoint);
        std::sort(Deep, Deep + Many);
        // A door may stand open, and then there is nothing behind its moulding for a shadow to lie on.
        const double Is_ = Many >= 3 && !Is.bFoot ? Deep[Many / 2] : 0.;
        const bool bUnder = How.bSill && Feel(0., -24., 1.4) == 1;
        Lay(DustSlot, [&](PalmFacade::FShape& On, const PalmFacade::FSpot& By) { PalmFacade::Shade(On, By, How, Is_, bUnder); });
        W.Reveals += Is_ > 3.;
    }
    W.Bowed += bRound;
    ++W.Windows;
    Under.AddUnique(Piece.Part);
    return true;
}

bool UPalmFacadeTrim::Post(int32 I)
{
    FWork& W = *Work;
    const FWork::FPostAt& Is = W.Posts[I];
    const int32 Many = Is.Outline.Num();
    if (Many < 3 || Many > 72 || (!Is.bFoot && !Is.bHead)) return false;
    FVector Mid = FVector::ZeroVector;
    for (const FVector& P : Is.Outline) Mid += P / Many;
    // Its ground, from the four sides, and whether they are free.
    double Ground = 0., Least = 1.e9, Most = -1.e9;
    int32 Felt = 0, Free = 0;
    FHitResult Hit;
    for (int32 K = 0; K < 4; ++K)
    {
        const FVector Way = FRotator(0., K * 90. + FMath::RadiansToDegrees(FMath::Atan2(Is.Outline[1].Y - Is.Outline[0].Y, Is.Outline[1].X - Is.Outline[0].X)), 0.).Vector();
        double Reach = 0.;
        for (const FVector& P : Is.Outline) Reach = FMath::Max(Reach, (P - Mid) | Way);
        const FVector Side(Mid.X + Way.X * (Reach + 9.), Mid.Y + Way.Y * (Reach + 9.), 0.);
        if (!Ray(Hit, FVector(Side.X, Side.Y, Is.Low + 120.), FVector(Side.X, Side.Y, Is.Low - 90.), false)) continue;
        ++Felt; Ground += Hit.ImpactPoint.Z; Least = FMath::Min(Least, Hit.ImpactPoint.Z); Most = FMath::Max(Most, Hit.ImpactPoint.Z);
        const FVector Level(Mid.X, Mid.Y, Hit.ImpactPoint.Z + 60.);
        if (Ray(Hit, Level + Way * (Reach + 40.), Level + Way * (Reach - 4.), false) && FMath::Abs(((Hit.ImpactPoint - Mid) | Way) - Reach) < 2.5) ++Free;
    }
    if (Felt < 3 || Free < 3 || Most - Least > 4.) return false;
    Ground = Least;
    if (Ground < Is.Low - 6. || Is.High - Ground < 200.) return false;
    std::vector<PalmFacade::FVec> Outline;
    for (const FVector& P : Is.Outline) Outline.push_back(To(P));
    FWork::FGroup& Group = W.Of(Is.Colour, Is.House, FVector(Mid.X, Mid.Y, Ground), Is.bOurs);
    const double Past = FMath::Fmod(FMath::Abs(Mid.X * 3.1 + Mid.Y * 1.7), 512.);
    if (Is.bFoot) PalmFacade::Collar(Group.Shape[FootSlot], Outline, Ground, {{-3., 3.4}, {31., 3.4}, {32.4, 2.9, true}, {33.6, 1.7, true}, {34.6, -.6}}, Past, PalmFacade::Sheet * .742, PalmFacade::Sheet * .515);
    // Its head is right below what it carries.
    const FVector Beside = FVector(Is.Outline[0].X, Is.Outline[0].Y, 0.) + (FVector(Is.Outline[0].X - Mid.X, Is.Outline[0].Y - Mid.Y, 0.)).GetSafeNormal() * 7.;
    const bool bCarries = Ray(Hit, FVector(Beside.X, Beside.Y, Ground + 190.), FVector(Beside.X, Beside.Y, Is.High + 30.), false);
    const double Head = bCarries ? FMath::Min(Is.High, Hit.ImpactPoint.Z) : Is.High;
    if (Is.bHead && Head - Ground > 210.)
    {
        if (bCarries) PalmFacade::Collar(Group.Shape[TrimSlot], Outline, Head, {{-17., -.6}, {-16.4, 1.8}, {-12.6, 1.8}, {-11.8, 2.6}, {-8., 3., true}, {-5., 4.8, true}, {-3.6, 6.4}, {.4, 6.4}}, Past, 24.);
        else PalmFacade::Collar(Group.Shape[TrimSlot], Outline, Head, {{-15., -.6}, {-14.4, 1.8}, {-10.6, 1.8}, {-9.8, 2.6}, {-7., 3.6, true}, {-5., 4.6}, {-2.4, 4.6}, {-1.2, -.6}}, Past, 24.);
    }
    ++W.PostsUp;
    W.Taken.Add(Is.Owner);
    if (!Is.bOurs) Under.AddUnique(Is.Part);
    return true;
}

void UPalmFacadeTrim::Foot(int32 I)
{
    FWork& W = *Work;
    const FWork::FFootAt& Is = W.Feet[I];
    const FVector Right = Is.Out ^ FVector::UpVector;
    const double Long = (Is.B - Is.A) | Right;
    if (Long < 20. || Long > 6000. || W.Taken.Contains(Is.Owner)) return;
    const int32 Steps = FMath::Max(1, FMath::RoundToInt32(Long / 34.));
    std::vector<PalmFacade::FVec> Way;
    std::vector<uint8> Lies;
    FHitResult Hit;
    const auto Wall = [&](const FVector& On, double Up, double Deep) { return Ray(Hit, On + FVector::UpVector * Up + Is.Out * 42., On + FVector::UpVector * Up - Is.Out * Deep, false) ? (Hit.ImpactPoint - On) | Is.Out : -99.; };
    const auto Shut = [&]()
    {
        if (Way.size() >= 2 && (Way.back() - Way.front()).Size() >= 24.)
        {
            const FVector L = From(Way.front()), R = From(Way.back());
            FWork::FStretch& One = W.Stretches.AddDefaulted_GetRef();
            One.Group = &W.Of(Is.Colour, Is.House, L, Is.bOurs);
            // Round an outer corner the next one meets it.
            One.bOutLeft = Wall(L - Right * 5., 14., 24.) < -90.;
            One.bOutRight = Wall(R + Right * 5., 14., 24.) < -90.;
            One.Past = FMath::Fmod((L | Right) + 65536., 65536.);
            for (size_t K = 1; K < Way.size(); ++K) { One.Sides.push_back(To(Is.Out)); One.Lies.push_back(Lies[K - 1] && Lies[K]); }
            One.Way = Way;
            if (!Is.bOurs) Under.AddUnique(Is.Part);
            ++W.FeetUp; W.FootLong += (R - L).Size() * .01;
        }
        Way.clear(); Lies.clear();
    };
    for (int32 K = 0; K <= Steps; ++K)
    {
        const double R = Long * K / Steps, In = FMath::Clamp(R, 2.5, FMath::Max(2.5, Long - 2.5));
        const FVector On = Is.A + Right * R, Felt = Is.A + Right * In;
        bool bGood = Ray(Hit, Felt + Is.Out * 9. + FVector::UpVector * 60., Felt + Is.Out * 9. - FVector::UpVector * 70., false) && Hit.ImpactNormal.Z > .9;
        const double Ground = Hit.ImpactPoint.Z;
        if (bGood)
        {
            const FVector Low(Felt.X, Felt.Y, Ground);
            bGood = FMath::Abs(Wall(Low, 7., 4.)) < 1.6 && FMath::Abs(Wall(Low, SkirtHigh + 2., 4.)) < 1.6;
        }
        if (!bGood) { Shut(); continue; }
        if (!Way.empty() && FMath::Abs(Ground - Way.back().Z) > 3.) Shut();
        Way.push_back({On.X, On.Y, Ground});
        Lies.push_back(Level(Felt + Is.Out * 22., Ground));
    }
    Shut();
}

// Whether the ground goes on as high as that, so that dust can lie on it.
bool UPalmFacadeTrim::Level(const FVector& At, double Ground) const
{
    FHitResult Hit;
    return Work->Dirt && (Work->Asked & 128) && Ray(Hit, FVector(At.X, At.Y, Ground + 30.), FVector(At.X, At.Y, Ground - 9.), false) && FMath::Abs(Hit.ImpactPoint.Z - Ground) < .8;
}

// Along the foot of a wall that turns. Each of its sides has to have the wall and the ground where they are said to be; where that ends, at a door, a step or a box of flowers, it ends, and begins anew behind.
void UPalmFacadeTrim::Rim(int32 I)
{
    FWork& W = *Work;
    const FWork::FRimAt& Is = W.Rims[I];
    const double High = Is.bLow ? LowHigh : Is.bAlone ? AloneHigh : SkirtHigh, Proud = Is.bLow ? LowProud : Is.bAlone ? AloneProud : SkirtProud;
    struct FBit { FVector A, B, Out; double Za = 0., Zb = 0.; bool bGood = false, bLies = false; };
    TArray<FBit> Bits;
    for (int32 K = 0; K < Is.Looks.Num(); ++K)
    {
        const FVector &A = Is.At[K], &B = Is.At[(K + 1) % Is.At.Num()];
        const int32 Many = FMath::Clamp(FMath::RoundToInt32(FVector::Dist2D(A, B) / 45.), 1, 60);
        for (int32 N = 0; N < Many; ++N) Bits.Add({FMath::Lerp(A, B, N / double(Many)), FMath::Lerp(A, B, (N + 1) / double(Many)), Is.Looks[K]});
    }
    FHitResult Hit;
    const auto Feel = [&](const FVector& On, const FVector& Out, double& Ground)
    {
        if (!Ray(Hit, On + Out * 9. + FVector::UpVector * 60., On + Out * 9. - FVector::UpVector * 70., false) || Hit.ImpactNormal.Z < .9) return false;
        Ground = Hit.ImpactPoint.Z;
        // What is no higher than a step is one.
        for (const double U : {7., High + 2., 34.})
        {
            if (U > 33. && !Is.bLow) break;
            const FVector At(On.X, On.Y, Ground + U);
            if (!Ray(Hit, At + Out * 42., At - Out * 4., false) || FMath::Abs((Hit.ImpactPoint - At) | Out) > 1.6) return false;
        }
        return true;
    };
    for (FBit& Bit : Bits)
    {
        const double Long = FVector::Dist2D(Bit.A, Bit.B), In = Long < 16. ? .5 : .12;
        if (!Feel(FMath::Lerp(Bit.A, Bit.B, In), Bit.Out, Bit.Za)) continue;
        Bit.Zb = Bit.Za;
        if (In < .5)
        {
            // Up or down a ramp it goes along with it.
            if (!Feel(FMath::Lerp(Bit.A, Bit.B, 1. - In), Bit.Out, Bit.Zb)) continue;
            const double Rise = (Bit.Zb - Bit.Za) / (1. - 2. * In);
            if (FMath::Abs(Rise) > .3 * Long) continue;
            Bit.Za -= Rise * In; Bit.Zb += Rise * In;
        }
        Bit.bGood = true;
        Bit.bLies = Level((Bit.A + Bit.B) * .5 + Bit.Out * 22., (Bit.Za + Bit.Zb) * .5);
    }
    const int32 Many = Bits.Num();
    const auto On = [&](int32 K) { const FBit &A = Bits[(K + Many - 1) % Many], &B = Bits[K % Many]; return A.bGood && B.bGood && FMath::Abs(A.Zb - B.Za) < 1.6; };
    int32 First = 0;
    bool bRing = Is.bRing;
    if (Is.bRing) for (int32 K = 0; K < Many; ++K) if (!On(K)) { First = K; bRing = false; break; }
    for (int32 K = 0; K < Many;)
    {
        if (!Bits[(First + K) % Many].bGood) { ++K; continue; }
        int32 Last = K;
        while (Last + 1 < Many && On(First + Last + 1) && (Is.bRing || First + Last + 1 < Many)) ++Last;
        double Long = 0.;
        for (int32 N = K; N <= Last; ++N) Long += FVector::Dist2D(Bits[(First + N) % Many].A, Bits[(First + N) % Many].B);
        if (Long >= 24.)
        {
            FWork::FStretch& One = W.Stretches.AddDefaulted_GetRef();
            const FBit& From_ = Bits[(First + K) % Many];
            // The walls that stand alone have no colour, they are grey plaster by their picture; the low ones are the darker ones.
            One.Group = &W.Of(Is.Colour, Is.House, From_.A, false, !Is.bAlone ? .84f : Is.bLow ? .42f : .53f);
            One.High = High; One.Proud = Proud; One.bRing = bRing;
            One.Past = FMath::Fmod((From_.A | (From_.Out ^ FVector::UpVector)) + 65536., 65536.);
            for (int32 N = K; N <= Last; ++N)
            {
                const FBit& Bit = Bits[(First + N) % Many];
                const double Before = N > K || bRing ? (Bits[(First + N + Many - 1) % Many].Zb + Bit.Za) * .5 : Bit.Za;
                One.Way.push_back({Bit.A.X, Bit.A.Y, Before});
                One.Sides.push_back(To(Bit.Out)); One.Lies.push_back(Bit.bLies);
                if (N == Last && !bRing) One.Way.push_back({Bit.B.X, Bit.B.Y, Bit.Zb});
            }
            Under.AddUnique(Is.Part);
            ++W.RimsUp; W.RimLong += Long * .01;
        }
        K = Last + 1;
    }
}

// One stretch goes on in the next piece of the wall, straight on, round a corner or into a bend: then they are one, with one picture along all of it.
void UPalmFacadeTrim::Sew()
{
    TArray<FWork::FStretch>& All = Work->Stretches;
    if (Work->Asked & 32)
    {
        TMultiMap<FIntPoint, int32> Starts;
        const auto Cell = [](const PalmFacade::FVec& P) { return FIntPoint(FMath::FloorToInt32(P.X / 8.), FMath::FloorToInt32(P.Y / 8.)); };
        for (int32 I = 0; I < All.Num(); ++I) if (!All[I].bRing) Starts.Add(Cell(All[I].Way.front()), I);
        for (int32 I = 0; I < All.Num(); ++I)
        {
            for (bool bOn = !All[I].bRing && !All[I].bGone; bOn;)
            {
                bOn = false;
                bool bRound = false;
                FWork::FStretch& A = All[I];
                const PalmFacade::FVec End = A.Way.back();
                const FIntPoint At = Cell(End);
                for (int32 Dx = -1; Dx <= 1 && !bOn && !bRound; ++Dx) for (int32 Dy = -1; Dy <= 1 && !bOn && !bRound; ++Dy) for (auto It = Starts.CreateConstKeyIterator(At + FIntPoint(Dx, Dy)); It; ++It)
                {
                    FWork::FStretch& B = All[It.Value()];
                    if (B.bGone || B.Group != A.Group || B.High != A.High || (B.Way.front() - End).Size() > 1.3 || (A.Sides.back() | B.Sides.front()) < -.2) continue;
                    if (&B == &A) { A.Way.pop_back(); A.bRing = bRound = true; break; }
                    A.Way.insert(A.Way.end(), B.Way.begin() + 1, B.Way.end());
                    A.Sides.insert(A.Sides.end(), B.Sides.begin(), B.Sides.end());
                    A.Lies.insert(A.Lies.end(), B.Lies.begin(), B.Lies.end());
                    A.bOutRight = B.bOutRight; B.bGone = true; bOn = true;
                    break;
                }
            }
        }
    }
    for (FWork::FStretch& Each : All)
    {
        if (Each.bGone) continue;
        // Where it runs on straight and level there is nothing to be kept.
        std::vector<PalmFacade::FVec> Way = {Each.Way[0]}, Sides;
        std::vector<uint8> Lies;
        for (size_t K = 0; K < Each.Sides.size(); ++K)
        {
            const PalmFacade::FVec& End = Each.Way[(K + 1) % Each.Way.size()];
            const bool bLast = Each.bRing && K + 1 == Each.Sides.size();
            if (!Sides.empty() && !bLast && (Sides.back() | Each.Sides[K]) > .99999 && Lies.back() == Each.Lies[K])
            {
                const PalmFacade::FVec& A = Way[Way.size() - 2];
                const PalmFacade::FVec& B = Way.back();
                const double Whole = (End - A).Size(), Part = (B - A).Size();
                if (Whole > 1. && FMath::Abs(A.Z + (End.Z - A.Z) * Part / Whole - B.Z) < .15) { Way.back() = End; continue; }
            }
            Sides.push_back(Each.Sides[K]); Lies.push_back(Each.Lies[K]);
            if (!bLast) Way.push_back(End);
        }
        double Turns = 0.;
        for (size_t K = 1; K < Sides.size(); ++K) if (const double Same = Sides[K - 1] | Sides[K]; Same > .9 && Same < .99999) Turns += FMath::Acos(Same);
        Work->BendsUp += Turns > .3;
        // The dust first: it ends where the wall ends, not where the skirting does.
        for (size_t K = 0; K < Sides.size() && Work->Dirt;)
        {
            if (!Lies[K]) { ++K; continue; }
            size_t L = K;
            while (L + 1 < Sides.size() && Lies[L + 1]) ++L;
            const bool bWhole = Each.bRing && K == 0 && L + 1 == Sides.size();
            std::vector<PalmFacade::FVec> Its(Way.begin() + long(K), Way.begin() + long(FMath::Min(L + 2, Way.size())));
            if (!bWhole && Its.size() < L + 2 - K) Its.push_back(Way[0]);
            PalmFacade::Dust(Each.Group->Shape[DustSlot], Its, std::vector<PalmFacade::FVec>(Sides.begin() + long(K), Sides.begin() + long(L + 1)), Each.Proud, Each.Past + double(K) * 41., bWhole);
            K = L + 1;
        }
        if (Each.bOutLeft && !Each.bRing) Way.front() = Way.front() - (Sides.front() ^ PalmFacade::Up) * (Each.Proud - .1);
        if (Each.bOutRight && !Each.bRing) Way.back() = Way.back() + (Sides.back() ^ PalmFacade::Up) * (Each.Proud - .1);
        PalmFacade::SkirtingRound(Each.Group->Shape[FootSlot], Way, Sides, Each.High, Each.Proud, Each.Past, Each.bRing);
    }
    All.Reset();
}

bool UPalmFacadeTrim::Fit()
{
    FWork& W = *Work;
    if (Next == 0)
    {
        if (W.Asked & (128 | 256)) W.Dirt = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmDetail/M_PalmStain.M_PalmStain"), nullptr, LOAD_NoWarn | LOAD_Quiet);
        if (W.Dirt) Kept.Add(W.Dirt);
        if (W.Asked & 2) Join();
        if (W.Asked & 4) Rounds();
    }
    const int32 Opens = W.Asked & 2 ? W.Opens.Num() : 0, Posts = W.Asked & 8 ? W.Posts.Num() : 0, Feet = W.Asked & 16 ? W.Feet.Num() : 0, Rims = W.Asked & 16 ? W.Rims.Num() : 0;
    for (int32 Left = 10; Left > 0 && Next < Opens + Posts + Feet + Rims; --Left, ++Next)
    {
        if (Next < Opens) Window(Next);
        else if (Next < Opens + Posts) Post(Next - Opens);
        else if (Next < Opens + Posts + Feet) Foot(Next - Opens - Posts);
        else { Rim(Next - Opens - Posts - Feet); Left -= 2; }
    }
    if (Next == 0) Next = 1;
    if (Next < Opens + Posts + Feet + Rims) return false;
    Sew();
    return true;
}

bool UPalmFacadeTrim::Paints()
{
    FWork& W = *Work;
    UMaterialInterface* const Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/World/Materials/M_Palm_Solid.M_Palm_Solid"), nullptr, LOAD_NoWarn | LOAD_Quiet);
    if (!Base || !W.Sheet.bIs) return false;
    UTexture2D* const Colours = PalmPicture::Make(W.Sheet.Colour);
    UTexture2D* const Bumps = PalmPicture::Make(W.Sheet.Normal);
    UTexture2D* const Mask = PalmPicture::Make(W.Sheet.Mask);
    if (!Colours || !Bumps || !Mask) return false;
    Kept.Add(Colours); Kept.Add(Bumps); Kept.Add(Mask);
    if (UTexture2D* const Dusts = W.Dirt ? PalmPicture::Make(W.Sheet.Dust) : nullptr)
    {
        Dust = UMaterialInstanceDynamic::Create(W.Dirt, this);
        Dust->SetTextureParameterValue(TEXT("Stains"), Dusts);
        Kept.Add(Dusts); Kept.Add(Dust);
    }
    const auto Made = [&](const FLinearColor& Tone, float Shade, const FHouse& House)
    {
        UMaterialInstanceDynamic* const Skin = UMaterialInstanceDynamic::Create(Base, this);
        Skin->SetTextureParameterValue(TEXT("Albedo"), Colours);
        Skin->SetTextureParameterValue(TEXT("Normals"), Bumps);
        Skin->SetTextureParameterValue(TEXT("SurfaceMask"), Mask);
        Skin->SetVectorParameterValue(TEXT("Glow"), FLinearColor::Black);
        Skin->SetVectorParameterValue(TEXT("UVScale"), FLinearColor(1.f, 1.f, 0.f, 0.f));
        Skin->SetVectorParameterValue(TEXT("UVOffset"), FLinearColor(0.f, 0.f, 0.f, 0.f));
        Skin->SetScalarParameterValue(TEXT("Roughness"), .8f);
        Skin->SetScalarParameterValue(TEXT("Metallic"), 0.f);
        Skin->SetScalarParameterValue(TEXT("Opacity"), 1.f);
        Skin->SetScalarParameterValue(TEXT("UseSurfaceMask"), 1.f);
        Kept.Add(Skin);
        FSkin& Is = Skins.AddDefaulted_GetRef();
        Is.Is = Skin; Is.House = House; Is.Colour = Tone; Is.Shade = Shade;
    };
    Made(FLinearColor::White, 1.f, {});                                                                // 0: the mouldings of all houses
    for (const TUniquePtr<FWork::FGroup>& Each : W.Groups) Made(Each->Colour, Each->Shade, Each->House);     // then the foot of each

    return true;
}

bool UPalmFacadeTrim::Build()
{
    FWork& W = *Work;
    if (Next == 0)
    {
        if (!Paints()) { Stage = EStage::Nothing; return true; }
        Colours(FMath::Clamp(PalmCity::Now(GetWorld()).Wet, 0.f, 1.f));
    }
    if (!W.Groups.IsValidIndex(Next)) return true;
    FWork::FGroup& Group = *W.Groups[Next++];
    if (!Dust) Group.Shape[DustSlot].Corners.clear();
    const FVector Middle = Group.Box.GetCenter().GridSnap(1.);
    const FPalmCast Cast = Pour(Group.Shape, Middle);
    if (Cast.Tris == 0) return false;
    UMaterialInterface* const By[] = {Skins[Next].Is.Get(), Skins[0].Is.Get(), Dust ? static_cast<UMaterialInterface*>(Dust) : Skins[0].Is.Get()};
    UStaticMesh* const Mesh = Cast.Mesh(this, MakeArrayView(By));
    if (!Mesh) return false;
    Kept.Add(Mesh);
    UStaticMeshComponent* const Part = NewObject<UStaticMeshComponent>(Holder, NAME_None, RF_Transient);
    Holder->AddInstanceComponent(Part);
    Part->SetMobility(EComponentMobility::Movable);
    Part->SetStaticMesh(Mesh);
    Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Part->SetGenerateOverlapEvents(false);
    Part->SetCanEverAffectNavigation(false);
    Part->SetCastShadow(true);                  // the depth is what it is for
    Part->SetReceivesDecals(false);
    Part->SetVisibleInRayTracing(false);
    Part->bAffectDistanceFieldLighting = false;
    Part->bAffectDynamicIndirectLighting = false;
    Part->SetupAttachment(Holder->GetRootComponent());
    Part->SetRelativeLocation(Middle);
    Part->SetCullDistance(16000.f);
    Part->RegisterComponent();
    if (Group.bOurs) OnOurs.Add(Part);
    W.Tris += Cast.Tris;
    ++Parts;
    PalmCity::Did(TEXT("facade trim"));
    return false;
}

void UPalmFacadeTrim::Colours(float Wet)
{
    WetShown = Wet;
    for (FSkin& Each : Skins)
    {
        UMaterialInstanceDynamic* const Skin = Each.Is.Get();
        if (!Skin) continue;
        if (const UMaterialInterface* const House = Each.House.Get()) Each.Colour = Colour(House);
        FLinearColor Tint = Each.Colour * (Each.Shade * (1.f - .2f * Wet));
        Tint.A = 1.f;
        Skin->SetVectorParameterValue(TEXT("Tint"), Tint);
        Skin->SetVectorParameterValue(TEXT("MaskMinimum"), FLinearColor(0.f, 0.f, .36f * Wet, 0.f));
    }
}

bool UPalmFacadeTrim::Step()
{
    UWorld& World = *GetWorld();
    switch (Stage)
    {
    case EStage::Waits:
    {
        if (!Work)
        {
            Work = MakeShared<FWork, ESPMode::ThreadSafe>();
            Work->Asked = Asked();
            Painting = Async(EAsyncExecution::ThreadPool, [Is = Work]() { PaintSheet(Is->Sheet); });
        }
        const UPalmFrontage* const Front = World.GetSubsystem<UPalmFrontage>();
        const UPalmMapBeachOursShapes* const Shapes = World.GetSubsystem<UPalmMapBeachOursShapes>();
        ++Waited;
        if (!Painting.IsReady() || !Black.bGround || (Front && !Front->IsSettled() && Waited < 3600) || (Shapes && Shapes->Begun() && !Shapes->IsOn() && Waited < 240)) return true;
        if (!Work->Sheet.bIs) { UE_LOG(LogTemp, Display, TEXT("PALM_FACADE_TRIM none why=no_picture")); Stage = EStage::Nothing; return true; }
        Holder = PalmTinyHolder(World);
        if (!Holder) { Stage = EStage::Nothing; return true; }
        Stage = EStage::Gathers; Next = LevelNow = 0;
        return false;
    }
    case EStage::Gathers: if (Gather()) { Stage = EStage::Reads; Next = 0; } return false;
    case EStage::Reads: if (Read()) { Stage = EStage::Fits; Next = 0; } return false;
    case EStage::Fits: if (Fit()) { Stage = EStage::Builds; Next = 0; } return false;
    case EStage::Builds:
    {
        if (!Build()) return false;
        if (Stage == EStage::Nothing) { UE_LOG(LogTemp, Display, TEXT("PALM_FACADE_TRIM none why=no_paint")); Work.Reset(); return true; }
        const FWork& W = *Work;
        UE_LOG(LogTemp, Display, TEXT("PALM_FACADE_TRIM houses=%d openings=%d round=%d posts=%d feet=%d foot_m=%.0f rims=%d rim_m=%.0f bends=%d dust=%d reveals=%d bowed=%d skipped=%d covered=%d blocked=%d uneven=%d pieces=%d shapes=%d of=%d of_openings=%d of_posts=%d of_feet=%d of_rims=%d tris=%d asked=%d ms=%.0f"),
            Parts, W.Windows, W.Round, W.PostsUp, W.FeetUp, W.FootLong, W.RimsUp, W.RimLong, W.BendsUp, Dust ? 1 : 0, W.Reveals, W.Bowed, W.Skipped, W.Over, W.Before, W.Uneven, W.Pieces.Num(), W.Readable, W.Kinds.Num(), W.Opens.Num(), W.Posts.Num(), W.Feet.Num(), W.Rims.Num(), W.Tris, W.Asked, Seconds * 1000.);
        Colours(FMath::Clamp(PalmCity::Now(&World).Wet, 0.f, 1.f));
        const int32 Was = W.Asked;
        Work.Reset();
        Next = Was;                             // what stands
        Stage = EStage::Stands;
        return true;
    }
    default: return true;
    }
}

void UPalmFacadeTrim::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UWorld* const World = GetWorld();
    if (!World || !PalmMap::Of(World).bLanes) return;
    const int32 Want = Asked();
    if (!Want) { if (Stage != EStage::Waits || Work) Clear(); return; }
    if (Stage == EStage::Nothing || !Black.Look(World)) return;
    if (Stage != EStage::Stands)
    {
        const double Began = FPlatformTime::Seconds();
        Black.Build([this]() { return Step(); });
        Seconds += FPlatformTime::Seconds() - Began;
        return;
    }
    if (Next != Want) { Clear(); return; }      // another switch: put up anew
    if (++Ticks % 30) return;
    // The colours of the houses change with a key, and so does whether our own shapes stand.
    const float Wet = FMath::Clamp(PalmCity::Now(World).Wet, 0.f, 1.f);
    bool bNew = FMath::Abs(Wet - WetShown) > .04f || (Wet <= 0.f && WetShown > 0.f);
    for (const FSkin& Each : Skins) if (const UMaterialInterface* const House = Each.House.Get(); House && !Colour(House).Equals(Each.Colour, .004f)) { bNew = true; break; }
    if (bNew) Colours(Wet);
    const UPalmMapBeachOursShapes* const Shapes = World->GetSubsystem<UPalmMapBeachOursShapes>();
    if (!Shapes) return;
    // Our own shapes are put up once more when the rest of the map has come, and may take a piece away that has a moulding by now.
    if (bHadOurs && Shapes->IsOn() && !Ours.IsValid())
    {
        bHadOurs = false;
        for (const TWeakObjectPtr<UStaticMeshComponent>& Part : Under)
            if (!Part.IsValid() || !Part->IsVisible()) { UE_LOG(LogTemp, Display, TEXT("PALM_FACADE_TRIM anew why=a_wall_has_gone")); Clear(); return; }
    }
    if (Shapes->IsOn() != bOursShown)
    {
        bOursShown = Shapes->IsOn();
        for (const TObjectPtr<UStaticMeshComponent>& Part : OnOurs) if (IsValid(Part)) Part->SetVisibility(bOursShown);
    }
}
