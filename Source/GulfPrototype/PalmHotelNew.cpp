#include "PalmHotelNew.h"
#include "PalmPackPaintTest.h"
#include "PalmAction.h"
#include "PalmBlastFx.h"
#include "PalmCityState.h"
#include "Algo/Reverse.h"
#include "Algo/Sort.h"
#include "Async/ParallelFor.h"
#include "Chaos/Convex.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "PhysicsEngine/BodySetup.h"
#include "PhysicsEngine/PhysicsConstraintComponent.h"
#include "RenderUtils.h"
#include "StaticMeshResources.h"
#include "Tasks/Task.h"
#include "TimerManager.h"

using namespace PalmHN;

namespace
{
enum ESlot : uint8 { SWall, STrim, SMint, SWhite, SRoomA, SRoomB, SRoomC, SFrame, SCloth, SWood, SCrack, SBrick, SConcrete, SCut, SDebris, SRubble, SBar, SFloor, SGlass, SCount = SGlass + 10 };
const TCHAR* SlotNames[SCount] = { TEXT("MI_HN_Wall"), TEXT("MI_HN_Trim"), TEXT("MI_HN_Mint"), TEXT("MI_HN_White"), TEXT("MI_HN_RoomA"), TEXT("MI_HN_RoomB"), TEXT("MI_HN_RoomC"), TEXT("MI_HN_Frame"),
    TEXT("MI_HN_Cloth"), TEXT("MI_HN_Wood"), TEXT("MI_HN_Crack"), TEXT("MI_HN_Brick"), TEXT("MI_HN_Concrete"), TEXT("MI_HN_Cut"), TEXT("MI_HN_Debris"), TEXT("MI_HN_Rubble"), TEXT("MI_HN_Bar"), TEXT("MI_HN_Floor"), TEXT("M_HN_Glass"), TEXT("X0"), TEXT("X1"), TEXT("X2"), TEXT("X3"), TEXT("X4"), TEXT("X5"), TEXT("X6"), TEXT("X7"), TEXT("X8") };

constexpr int32 Layers = int32(ELayer::Count);
constexpr double Long = 3000., Wide = 2400., Bay = 600., Slab = 22., Round = 160.;
const double Level[6] = { 0., 450., 820., 1190., 1560., 1930. };
constexpr double Cell = 160.;
constexpr double SmallestTraced = 45.;      // a smaller block is not worth an acceleration structure of its own
constexpr double FrameShare = .008;         // seconds of a frame for sending off what a hit broke out, and as many for making the walls without it
constexpr int32 MostThrown = 400;           // of the blocks a hit breaks out, the largest; the smaller ones fly as crumbs of their size
constexpr int32 MostSent = 48;              // of those a frame: the thread that draws needs four times as long for each as the one that makes them
constexpr int32 PerFrame = 36;              // new blocks a frame from what falls, and as many from what breaks when it lands; the rest waits for the next frames
constexpr int32 MostCrumbs = 14000;         // from then on those that have lain the longest fly again
constexpr int32 MostLooks = 1200;           // of them that look in one frame for what is in their way
constexpr double LookShare = .003;          // seconds of a frame for all their looks, when the work after a hit is paced
constexpr double Unseeing = .2;             // seconds one of them may fly on without having looked
constexpr ECollisionChannel PastWalls = ECC_GameTraceChannel18;     // the walls of these houses let it through, all else stops it, and nobody but the crumbs asks by it
constexpr double CutCube = 600.;            // what is cut is drawn, and hit, by cubes of this size
constexpr double Restless = 6.;             // seconds after anything moved in which many lying blocks a frame are asked whether something still carries them
constexpr double LargestTidied = 90., TidiedFrom = 2500.;     // the shape of the ruin is in the larger blocks: they stay, and so does everything he is near

struct FTook { double Sites = 0., Clip = 0., Join = 0., Cook = 0., Make = 0.; };
FTook Took;                                 // seconds since the last hit, for its line in the log
struct FLooks { int32 Flying = 0, Due = 0, Looked = 0, Said = 0; };
FLooks InSight;                             // of the crumbs in this frame, and how many slow frames have been told of since the last hit

uint32 Bit(ELayer L) { return 1u << uint32(L); }
bool Is(ELayer A, std::initializer_list<ELayer> In) { for (ELayer B : In) if (A == B) return true; return false; }
uint8 CutSlot(ELayer L)
{
    switch (L)
    {
    case ELayer::Column: case ELayer::Beam: case ELayer::Slab: case ELayer::Ledge: return SCut;
    case ELayer::Brick: case ELayer::Inner: return SBrick;
    case ELayer::Plaster: return SWhite;
    case ELayer::Glass: return SGlass;
    default: return SWood;
    }
}

int32 GritOf(ELayer L) { return L == ELayer::Glass ? 3 : L == ELayer::Plaster ? 2 : Is(L, { ELayer::Brick, ELayer::Inner }) ? 1 : 0; }        // the crumbs it leaves

double Torn(ELayer L)
{
    switch (L)
    {
    case ELayer::Column: return 215.; case ELayer::Beam: return 165.; case ELayer::Slab: return 230.; case ELayer::Brick: return 320.; case ELayer::Inner: return 330.;
    case ELayer::Ledge: return 300.; case ELayer::Plaster: return 420.; case ELayer::Glass: return 640.; default: return 450.;
    }
}
double CutReach(ELayer L)
{
    switch (L)
    {
    case ELayer::Column: return .45; case ELayer::Beam: return .6; case ELayer::Slab: return .8; case ELayer::Brick: return .95; case ELayer::Plaster: return 1.2; case ELayer::Glass: return 1.25; default: return .8;
    }
}
double Amp(ELayer L)
{
    switch (L)
    {
    case ELayer::Column: return 6.; case ELayer::Beam: return 6.; case ELayer::Slab: return 9.; case ELayer::Brick: return 7.; case ELayer::Inner: return 6.; case ELayer::Ledge: return 5.; case ELayer::Plaster: return 8.; default: return 0.;
    }
}
double Noise(const FVector& P) { return double(FMath::PerlinNoise3D(P)); }
double PolyArea(TConstArrayView<FVector> P)
{
    FVector S = FVector::ZeroVector;
    for (int32 I = 1; I + 1 < P.Num(); ++I) S += FVector::CrossProduct(P[I] - P[0], P[I + 1] - P[0]);
    return .5 * S.Size();
}
FVector Middle(TConstArrayView<FVector> P)
{
    FVector S = FVector::ZeroVector;
    for (const FVector& V : P) S += V;
    return P.Num() ? S / double(P.Num()) : S;
}
void Measure(FPart& Part)
{
    Part.Box = FBox(ForceInit);
    FVector Mid = FVector::ZeroVector;
    int32 Count = 0;
    for (const FFace& F : Part.F) for (const FVector& V : F.P) { Part.Box += V; Mid += V; ++Count; }
    if (!Count) return;
    Mid /= double(Count);
    FVector C = FVector::ZeroVector;
    double Vol = 0.;
    for (const FFace& F : Part.F)
        for (int32 I = 1; I + 1 < F.P.Num(); ++I)
        {
            const double W = FVector::DotProduct(F.P[0] - Mid, FVector::CrossProduct(F.P[I] - Mid, F.P[I + 1] - Mid)) / 6.;
            Vol += W;
            C += W * (Mid + F.P[0] + F.P[I] + F.P[I + 1]) / 4.;
        }
    Part.Vol = FMath::Abs(Vol);
    Part.C = FMath::Abs(Vol) > 1.e-3 ? C / Vol : Mid;
}
}

// Triangles by material, three corners to each.
struct FPalmHNMesh
{
    struct FCorner { FVector3f P, N, T; FVector2f Tex; FColor Tint; };
    TArray<FCorner> Of[SCount];
    bool bPlain = false;                        // no small bumps, for the form that is seen from afar

    void Tri(uint8 Slot, const FVector (&P)[3], const FVector (&Rest)[3], const FVector& N, const FVector& TexN, const float (&Soot)[3], float Dust)
    {
        if (FVector::CrossProduct(P[1] - P[0], P[2] - P[0]).SizeSquared() < 1.e-4) return;
        const FVector U = FMath::Abs(TexN.Z) > .8 ? FVector(1., 0., 0.) : FVector::CrossProduct(FVector::UpVector, TexN).GetSafeNormal();
        const FVector W = FVector::CrossProduct(TexN, U).GetSafeNormal();
        const FVector T = (U - N * FVector::DotProduct(U, N)).GetSafeNormal();
        const float Dusty = FMath::Pow(FMath::Clamp(Dust, 0.f, 1.f), 2.2f);
        for (int32 C : { 0, 2, 1 })
            Of[Slot].Add({ FVector3f(P[C]), FVector3f(N), FVector3f(T), FVector2f(float(FVector::DotProduct(Rest[C], U) * .01), float(-FVector::DotProduct(Rest[C], W) * .01)),
                FLinearColor(FMath::Pow(FMath::Clamp(Soot[C], 0.f, 1.f), 2.2f), Dusty, 0.f, 1.f).ToFColor(true) });
    }
};

struct PalmHN::FSolid
{
    struct FHull { TArray<FVector> Points; TArray<int32> Index; FBox Box; Chaos::FConvexPtr Shape; };
    TArray<FKBoxElem> Boxes;
    TArray<FHull> Hulls;
};

// A mesh the way the engine keeps it, and the shapes that go with it: everything of a UStaticMesh that may be made on any thread.
struct FPalmHNCast
{
    TUniquePtr<FStaticMeshRenderData> Data;
    TArray<uint8> Used;
    TArray<FKBoxElem> Boxes;
    TArray<FKConvexElem> Hulls;
    static constexpr int32 LikeLast = 8;        // so many corners back a triangle looks for its own
    static constexpr int32 WorthIt = 3 * 300;   // corners the plain form has to spare, or there is only the full one

    static int32 CornersOf(TConstArrayView<FPalmHNMesh> From)
    {
        int32 Count = 0;
        for (const FPalmHNMesh& M : From) for (const TArray<FPalmHNMesh::FCorner>& L : M.Of) Count += L.Num();
        return Count;
    }

    /** Plain: the same without the small bumps, drawn where the whole is less than PlainAt of the height of the picture. */
    void Fill(TConstArrayView<FPalmHNMesh> From, TConstArrayView<FPalmHNMesh> Plain = {}, float PlainAt = 0.f)
    {
        const int32 Count = CornersOf(From), Few = PlainAt > 0.f ? CornersOf(Plain) : 0;
        if (Count == 0) return;
        const bool bPlain = Few > 0 && Few * 2 < Count && Count - Few > WorthIt;
        Data = MakeUnique<FStaticMeshRenderData>();
        Data->AllocateLODResources(bPlain ? 2 : 1);
        const FBox3f Box = FillLod(Data->LODResources[0], From, Count);
        const FPositionVertexBuffer& Where = Data->LODResources[0].VertexBuffers.PositionVertexBuffer;
        const FVector3f Mid = Box.GetCenter();
        float Far = 0.f;
        for (uint32 V = 0; V < Where.GetNumVertices(); ++V) Far = FMath::Max(Far, (Where.VertexPosition(V) - Mid).SizeSquared());
        Data->Bounds = FBoxSphereBounds(FVector(Mid), FVector(Box.GetExtent()), FMath::Sqrt(double(Far)));
        Data->ScreenSize[0].Default = 1.f;
        if (!bPlain) return;
        FillLod(Data->LODResources[1], Plain, Few);
        Data->ScreenSize[1].Default = PlainAt;
    }

    FBox3f FillLod(FStaticMeshLODResources& Lod, TConstArrayView<FPalmHNMesh> From, int32 Count)
    {
        FPositionVertexBuffer& Where = Lod.VertexBuffers.PositionVertexBuffer;
        FStaticMeshVertexBuffer& Skin = Lod.VertexBuffers.StaticMeshVertexBuffer;
        FColorVertexBuffer& Tint = Lod.VertexBuffers.ColorVertexBuffer;
        // A face comes as a fan of triangles. A corner that is the same, to the bit, as one of the last few is that one.
        TArray<const FPalmHNMesh::FCorner*> Own;
        TArray<uint32> Index;
        Own.Reserve(Count); Index.Reserve(Count);
        for (int32 S = 0; S < SCount; ++S)
        {
            const int32 First = Index.Num(), FirstOwn = Own.Num();
            for (const FPalmHNMesh& M : From)
                for (const FPalmHNMesh::FCorner& C : M.Of[S])
                {
                    int32 Same = Own.Num() - 1;
                    const int32 Last = FMath::Max(FirstOwn, Own.Num() - LikeLast);
                    while (Same >= Last && (Own[Same]->P.X != C.P.X || FMemory::Memcmp(Own[Same], &C, sizeof(C)) != 0)) --Same;
                    Index.Add(uint32(Same >= Last ? Same : Own.Add(&C)));
                }
            if (Index.Num() == First) continue;
            FStaticMeshSection& Section = Lod.Sections.AddDefaulted_GetRef();
            Section.MaterialIndex = Used.AddUnique(uint8(S));
            Section.FirstIndex = uint32(First);
            Section.MinVertexIndex = uint32(FirstOwn);
            Section.MaxVertexIndex = uint32(Own.Num() - 1);
            Section.NumTriangles = uint32(Index.Num() - First) / 3;
            Section.bEnableCollision = Section.bCastShadow = true;
        }
        const uint32 At = uint32(Own.Num());
        Skin.SetUseFullPrecisionUVs(true);
        Where.Init(At); Skin.Init(At, 1u); Tint.Init(At);
        FBox3f Box(ForceInit);
        for (uint32 V = 0; V < At; ++V)
        {
            const FPalmHNMesh::FCorner& C = *Own[V];
            Where.VertexPosition(V) = C.P;
            Skin.SetVertexTangents(V, C.T, -FVector3f::CrossProduct(C.N, C.T).GetSafeNormal(), C.N);
            Skin.SetVertexUV(V, 0, C.Tex);
            Tint.VertexColor(V) = C.Tint;
            Box += C.P;
        }
        const EIndexBufferStride::Type Bits = At > 65535 ? EIndexBufferStride::Force32Bit : EIndexBufferStride::Force16Bit;
        Lod.IndexBuffer.TrySetAllowCPUAccess(false);
        Lod.IndexBuffer.SetIndices(Index, Bits);
        Lod.DepthOnlyIndexBuffer.SetIndices(Index, Bits);       // with it all the sections cast their shadow in one draw
        Lod.DepthOnlyNumTriangles = Count / 3;
        Lod.bHasDepthOnlyIndices = Lod.bHasColorVertexData = true;
        return Box;
    }

    void Collide(const PalmHN::FSolid& Solid)
    {
        Boxes.Append(Solid.Boxes);
        Hulls.Reserve(Hulls.Num() + Solid.Hulls.Num());
        for (const PalmHN::FSolid::FHull& H : Solid.Hulls)
        {
            FKConvexElem& Hull = Hulls.AddDefaulted_GetRef();
            Hull.VertexData = H.Points; Hull.IndexData = H.Index; Hull.ElemBox = H.Box;
            Hull.SetConvexMeshObject(Chaos::FConvexPtr(H.Shape), FKConvexElem::EConvexDataUpdateMethod::UpdateConvexDataOnlyIfMissing);
        }
    }
};

namespace
{
// Walls that are being made anew while the old ones still stand: their triangles and shapes, and then, on the game thread, the parts that take the place of the old ones.
// What a piece is made of must not change in between. Whoever is about to change it has them hung first.
struct FWalls
{
    const UObject* House = nullptr;
    TArray<FPalmHNCast> Casts;
    TFunction<void()> Cast, Hang;
    double Took = 0.;
    uint64 Since = GFrameCounter;
    UE::Tasks::FTask Task;
};
TUniquePtr<FWalls> Walls;                   // only of the house nobody drives through: the other one changes its pieces whenever a car comes
bool bAside = false;                        // the next ones are left to the threads behind

bool Makes(const UObject* House) { return Walls && Walls->House == House; }
bool Hung(const UObject* House, bool bWait)     // false: they are not ready
{
    if (!Makes(House)) return true;
    if (!bWait && !Walls->Task.IsCompleted()) return false;
    Walls->Task.Wait();
    const TUniquePtr<FWalls> Done = MoveTemp(Walls);
    Done->Hang();
    return true;
}
}

bool UPalmHotelNew::Wanted()
{
    static int32 Want = -1;
    if (Want < 0) { int32 V = 0; Want = FParse::Value(FCommandLine::Get(), TEXT("-PalmHotelNew="), V) && V != 0 ? 1 : 0; }
    return Want == 1;
}
UPalmHotelNew* UPalmHotelNew::Of(const UObject* WorldContext)
{
    const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
    return World ? World->GetSubsystem<UPalmHotelNew>() : nullptr;
}
static FAutoConsoleCommandWithWorldAndArgs CmdHotelNewBlast(TEXT("palm.HotelNew.Blast"), TEXT("palm.HotelNew.Blast X Y Z [reach]: a hit at a place of the map (the new hotel only)"),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World)
    {
        UPalmHotelNew* Stage = UPalmHotelNew::Of(World);
        if (Stage && A.Num() >= 3)
        {
            const FVector Where(FCString::Atod(*A[0]), FCString::Atod(*A[1]), FCString::Atod(*A[2]));
            UE_LOG(LogTemp, Display, TEXT("PALM_HOTELNEW_ASKED %s"), *Stage->BlastAt(Where, A.Num() > 3 ? FCString::Atof(*A[3]) : 620.f));
            PalmCity::Happened(World, EPalmEvent::Blast, Where);        // so that the street hears of it, as it does of a rocket
        }
        if (Stage && World && A.Num() >= 5)
        {
            FActorSpawnParameters Params;
            Params.ObjectFlags |= RF_Transient;
            Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            const FVector At(FCString::Atod(*A[0]), FCString::Atod(*A[1]), FCString::Atod(*A[2]));
            if (auto* Fx = World->SpawnActor<APalmBlastFxActor>(At, FRotator::ZeroRotator, Params))
            {
                Fx->Begin(FName(*A[4]), { FName(*A[4]) }, 14.f, nullptr, FVector(-.7, .7, 0.), 60.f);
                PalmAction::Sound(Fx, TEXT("explosion_big"), .8f);
            }
        }
    }));
static FAutoConsoleCommandWithWorldAndArgs CmdHotelNewStatus(TEXT("palm.HotelNew.Status"), TEXT("palm.HotelNew.Status: how much of the two hotels stands, moves and lies, in the log"),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
    {
        if (World) World->ForEachSubsystem<UPalmHotelNew>([](const UPalmHotelNew* House) { UE_LOG(LogTemp, Display, TEXT("PALM_HOTELNEW_STATUS %s %s"), *House->GetClass()->GetName(), *House->Facts()); });
    }));
FString UPalmHotelNew::Status(UObject* WorldContext) { const UPalmHotelNew* S = Of(WorldContext); return S ? S->Facts() : FString(TEXT("none")); }
static TAutoConsoleVariable<float> CVarHotelNewFar(TEXT("palm.HotelNew.Far"), .12f, TEXT("Torn walls and heaps that fill less than this part of the picture's height are drawn without their small bumps. 0 = always in full, as before. Counts for what is made from then on."));
static TAutoConsoleVariable<int32> CVarHotelNewPace(TEXT("palm.HotelNew.Pace"), 1, TEXT("1 = after a hit one heavy thing a frame: what flies out first, then what falls, the looks of the crumbs get a share of a frame, and the walls are made anew behind it while the old ones still stand. 0 = side by side, as before."));
static TAutoConsoleVariable<int32> CVarHotelNewMaxBodies(TEXT("palm.HotelNew.MaxBodies"), 600, TEXT("How many lying blocks a house keeps before the small ones that nobody sees are taken away"));
double UPalmHotelNew::Clock() const { return GetWorld() ? GetWorld()->GetTimeSeconds() : 0.; }
FString UPalmHotelNew::Facts() const
{
    int32 Live = 0, Standing = 0, Rest = 0, Piled = 0;
    for (const FBody& B : Bodies) { if (B.bLive) ++Live; else if (B.Part.IsValid()) { ++Rest; Piled += B.Heap >= 0; } }
    for (const FPiece& P : Pieces) if (P.State == EState::Stands) ++Standing;
    int32 Fly = 0;
    for (const FCrumb& C : Small) if (C.bLive) ++Fly;
    int64 Triangles = 0, Corners = 0, Plain = 0;
    if (Holder) Holder->ForEachComponent<UStaticMeshComponent>(false, [&](const UStaticMeshComponent* Part)
    {
        const UStaticMesh* Mesh = Part->IsVisible() && !Part->IsA<UInstancedStaticMeshComponent>() ? Part->GetStaticMesh().Get() : nullptr;
        if (Mesh) { Triangles += Mesh->GetNumTriangles(0); Corners += Mesh->GetNumVertices(0); Plain += Mesh->GetNumTriangles(Mesh->GetNumLODs() - 1); }
    });
    return FString::Printf(TEXT("built=%d hits=%d standing=%d moving=%d resting=%d piled=%d made=%d splits=%d waiting_falls=%d crumbs=%d flying=%d puffs=%d triangles=%lld corners=%lld plain=%lld"), bBuilt ? 1 : 0, Hits.Num(), Standing, Live, Rest, Piled, MadeBodies, Splits, Falls.Num(), Small.Num(), Fly, PuffsMade, Triangles, Corners, Plain);
}
void UPalmHotelNew::Deinitialize() { Clear(); Super::Deinitialize(); }

int32 UPalmHotelNew::BatchOf(const FString& Name)
{
    if (const int32* Found = BatchNames.Find(Name)) return *Found;
    const int32 Index = Batches.AddDefaulted();
    BatchNames.Add(Name, Index);
    return Index;
}
// A ray tries every shape of each thing whose box it meets, and a wall that is cut and still one thing has got a thousand of them. So what is cut goes
// to the cube of the house it lies in; the next hit, too, then has to make only those cubes again that it changes.
int32 UPalmHotelNew::CubeOf(const FVector& P)
{
    const FIntVector At(FMath::FloorToInt32(P.X / CutCube), FMath::FloorToInt32(P.Y / CutCube), FMath::FloorToInt32(P.Z / CutCube));
    if (const int32* Found = Cubes.Find(At)) return *Found;
    const int32 Index = Batches.AddDefaulted();
    Cubes.Add(At, Index);
    return Index;
}
void UPalmHotelNew::Refresh(FPiece& Piece) const
{
    Piece.Box = FBox(ForceInit); Piece.C = FVector::ZeroVector; Piece.Vol = 0.;
    for (FPart& Part : Piece.Parts) { Measure(Part); Piece.Box += Part.Box; Piece.C += Part.C * Part.Vol; Piece.Vol += Part.Vol; }
    Piece.C = Piece.Vol > 1.e-3 ? Piece.C / Piece.Vol : Piece.Box.GetCenter();
    Piece.Solid.Reset();
}
int32 UPalmHotelNew::AddPrism(ELayer Layer, const TArray<FVector2D>& In, double Z0, double Z1, uint8 Side, uint8 Top, uint8 Bottom, int32 Batch, int32 Join, int32 SlotOfSide, uint8 SlotThere)
{
    TArray<FVector2D> Poly = In;
    double Area = 0.;
    for (int32 I = 0; I < Poly.Num(); ++I) { const FVector2D& A = Poly[I]; const FVector2D& B = Poly[(I + 1) % Poly.Num()]; Area += A.X * B.Y - A.Y * B.X; }
    if (FMath::Abs(Area) < 1. || Z1 - Z0 < .2) return -1;
    if (Area < 0.) Algo::Reverse(Poly);
    FPart Part;
    const int32 N = Poly.Num();
    for (int32 I = 0; I < N; ++I)
    {
        const FVector2D A = Poly[I], B = Poly[(I + 1) % N];
        if ((B - A).SizeSquared() < .01) continue;
        FFace& F = Part.F.AddDefaulted_GetRef();
        F.P = { FVector(A.X, A.Y, Z0), FVector(B.X, B.Y, Z0), FVector(B.X, B.Y, Z1), FVector(A.X, A.Y, Z1) };
        F.N = FVector(B.Y - A.Y, A.X - B.X, 0.).GetSafeNormal();
        F.Slot = I == SlotOfSide ? SlotThere : Side;
    }
    FFace& Up = Part.F.AddDefaulted_GetRef();
    for (const FVector2D& P : Poly) Up.P.Add(FVector(P.X, P.Y, Z1));
    Up.N = FVector::UpVector; Up.Slot = Top;
    FFace& Down = Part.F.AddDefaulted_GetRef();
    for (int32 I = N - 1; I >= 0; --I) Down.P.Add(FVector(Poly[I].X, Poly[I].Y, Z0));
    Down.N = -FVector::UpVector; Down.Slot = Bottom;
    for (const FFace& F : Part.F) Part.Own.Add(FPlane(F.P[0], F.N));
    int32 Index = Join;
    if (Index < 0)
    {
        Index = Pieces.AddDefaulted();
        Pieces[Index].Layer = Layer;
        Pieces[Index].Batch = Batch;
        Batches[Batch].Pieces.Add(Index);
    }
    Pieces[Index].Parts.Add(MoveTemp(Part));
    Refresh(Pieces[Index]);
    if (Z0 <= 1. && Is(Layer, { ELayer::Column, ELayer::Brick, ELayer::Inner, ELayer::Plaster, ELayer::Slab })) Pieces[Index].bAnchor = true;
    return Index;
}
int32 UPalmHotelNew::AddBox(ELayer Layer, const FVector& Min, const FVector& Max, uint8 Side, uint8 Top, uint8 Bottom, int32 Batch, int32 Join)
{
    return AddPrism(Layer, { FVector2D(Min.X, Min.Y), FVector2D(Max.X, Min.Y), FVector2D(Max.X, Max.Y), FVector2D(Min.X, Max.Y) }, Min.Z, Max.Z, Side, Top, Bottom, Batch, Join);
}

namespace
{
struct FRun { FVector2D O, U, N; double From, To; int32 Bays; };
TArray<FVector2D> WallPoly(const FRun& R, double U0, double U1, double D0, double D1)
{
    return { R.O + R.U * U0 - R.N * D0, R.O + R.U * U0 - R.N * D1, R.O + R.U * U1 - R.N * D1, R.O + R.U * U1 - R.N * D0 };
}
TArray<FVector2D> RingPoly(const FVector2D& C, double A0, double A1, double R0, double R1)
{
    auto At = [&C](double A, double R) { return C + FVector2D(FMath::Cos(A), FMath::Sin(A)) * R; };
    return { At(A0, R0), At(A0, R1), At(A1, R1), At(A1, R0) };
}
}

void UPalmHotelNew::Design()
{
    const FRun Runs[4] = {
        { FVector2D(0., 0.), FVector2D(1., 0.), FVector2D(0., -1.), Round, Wide - Round, 4 },
        { FVector2D(0., 0.), FVector2D(0., 1.), FVector2D(-1., 0.), Round, Long, 5 },
        { FVector2D(Wide, 0.), FVector2D(0., 1.), FVector2D(1., 0.), Round, Long, 5 },
        { FVector2D(0., Long), FVector2D(1., 0.), FVector2D(0., 1.), 25., Wide - 25., 4 } };
    auto Sill = [](int32 S) { return Level[S] + (S == 0 ? 55. : 88.); };
    auto Head = [](int32 S) { return Level[S] + (S == 0 ? 322. : 268.); };
    const uint8 Rooms[3] = { SRoomA, SRoomB, SRoomC };
    TArray<int32> CardOf;

    for (int32 Side = 0; Side < 4; ++Side)
    {
        const FRun& R = Runs[Side];
        for (int32 S = 0; S < 5; ++S)
        {
            const double L = Level[S], T = Level[S + 1] - Slab;
            const FString Tag = FString::Printf(TEXT("%dq%d"), Side, S);
            const int32 BBrick = BatchOf(TEXT("brick") + Tag), BPlaster = BatchOf(TEXT("plaster") + Tag), BFit = BatchOf(TEXT("fit") + Tag), BGlass = BatchOf(TEXT("glass") + Tag);
            for (int32 B = 0; B < R.Bays; ++B)
            {
                const double A0 = FMath::Max(R.From, B * Bay), A1 = FMath::Min(R.To, (B + 1) * Bay);
                double W0 = B * Bay + 120., W1 = B * Bay + 480.;
                if (Side < 3 && B == 0) W0 = 235.;
                if (Side == 0 && B == R.Bays - 1) W1 = Wide - 235.;
                const bool bDoor = Side == 0 && S == 0 && (B == 1 || B == 2);
                const double Z0 = bDoor ? 12. : Sill(S), Z1 = Head(S);
                const uint8 Paint = Rooms[(B * 2 + S + Side) % 3];
                auto Brick = [&](double U0, double U1, double Lo, double Hi) { if (U1 - U0 > 1. && Hi - Lo > 1.) AddPrism(ELayer::Brick, WallPoly(R, U0, U1, 0., 25.), Lo, Hi, SBrick, SBrick, SBrick, BBrick, -1, 1, Paint); };
                Brick(A0, A1, L, Z0); Brick(A0, W0, Z0, Z1); Brick(W1, A1, Z0, Z1); Brick(A0, A1, Z1, T);
                const double P0 = Side == 3 && B == 0 ? -4. : A0, P1 = Side == 3 && B == R.Bays - 1 ? Wide + 4. : A1;
                const double Before = S == 0 ? 0. : Head(S - 1);
                AddPrism(ELayer::Plaster, WallPoly(R, P0, P1, -4., 0.), Before, Z0, SWall, SWall, SWall, BPlaster);
                AddPrism(ELayer::Plaster, WallPoly(R, P0, W0, -4., 0.), Z0, Z1, S == 0 ? SWall : STrim, SWall, SWall, BPlaster);
                AddPrism(ELayer::Plaster, WallPoly(R, W1, P1, -4., 0.), Z0, Z1, S == 0 ? SWall : STrim, SWall, SWall, BPlaster);
                if (S == 4) AddPrism(ELayer::Plaster, WallPoly(R, P0, P1, -4., 0.), Z1, 2050., SWall, SWall, SWall, BPlaster);

                if (S > 0)
                {
                    AddPrism(ELayer::Plaster, WallPoly(R, P0, P1, -7., -4.), Z0 - 34., Z0 - 26., SMint, SMint, SMint, BPlaster);
                    AddPrism(ELayer::Plaster, WallPoly(R, P0, P1, -7., -4.), Z0 - 52., Z0 - 44., SMint, SMint, SMint, BPlaster);
                }

                int32 Fit = AddPrism(ELayer::Fit, WallPoly(R, W0, W1, 7., 15.), Z0, Z0 + 6., SFrame, SFrame, SFrame, BFit);
                AddPrism(ELayer::Fit, WallPoly(R, W0, W1, 7., 15.), Z1 - 6., Z1, SFrame, SFrame, SFrame, BFit, Fit);
                for (int32 M = 0; M <= 3; ++M)
                {
                    const double At = FMath::Lerp(W0 + 3., W1 - 3., M / 3.);
                    AddPrism(ELayer::Fit, WallPoly(R, At - 3., At + 3., 7., 15.), Z0 + 6., Z1 - 6., SFrame, SFrame, SFrame, BFit, Fit);
                }
                CardOf.Reset();
                for (int32 M = 0; M < 3; ++M)
                    CardOf.Add(AddPrism(ELayer::Glass, WallPoly(R, FMath::Lerp(W0 + 3., W1 - 3., M / 3.) + 3., FMath::Lerp(W0 + 3., W1 - 3., (M + 1) / 3.) - 3., 10., 11.4), Z0 + 6., Z1 - 6., SGlass, SGlass, SGlass, BGlass));
                if (!bDoor) AddPrism(ELayer::Ledge, WallPoly(R, W0 - 12., W1 + 12., -13., 0.), Z0 - 8., Z0, SWhite, SWhite, SWhite, BFit);
                if (S > 0) AddPrism(ELayer::Ledge, WallPoly(R, A0, A1, -62., 0.), Z1 + 16., Z1 + 29., STrim, STrim, SWhite, BFit);

                UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
                UStaticMeshComponent* Card = NewObject<UStaticMeshComponent>(Holder);
                Card->SetMobility(EComponentMobility::Movable);
                Card->SetStaticMesh(Plane);
                Card->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                Card->SetCastShadow(false);
                Card->SetupAttachment(Holder->GetRootComponent());
                const FVector2D Mid = R.O + R.U * (.5 * (W0 + W1)) - R.N * 34.;
                const double Yaw = FMath::RadiansToDegrees(FMath::Atan2(R.N.Y, R.N.X)) - 90.;
                Card->SetRelativeTransform(FTransform(FRotator(0., Yaw, 90.), FVector(Mid.X, Mid.Y, .5 * (Z0 + Z1)), FVector((W1 - W0) / 100., (Z1 - Z0) / 100., 1.)));
                const uint32 Hash = (uint32(Side * 100 + S * 10 + B) + 17u) * 2654435761u;
                const bool bDark = float((Hash >> 9) % 1000u) < 380.f;
                DressRoom(Card, bDark, Hash, B + 3 * S + 2 * Side);
                Card->RegisterComponent();
                const int32 CardIndex = Cards.Add(Card);
                for (int32 G : CardOf) if (G >= 0) Pieces[G].Card = CardIndex;
            }
        }

        const int32 BTop = BatchOf(FString::Printf(TEXT("top%d"), Side));
        for (int32 B = 0; B < R.Bays; ++B)
        {
            const double A0 = FMath::Max(R.From, B * Bay), A1 = FMath::Min(R.To, (B + 1) * Bay);
            AddPrism(ELayer::Brick, WallPoly(R, A0, A1, 0., 20.), Level[5], 2050., SWall, SWall, SBrick, BTop);
            AddPrism(ELayer::Ledge, WallPoly(R, Side == 3 ? A0 - 25. * (B == 0) : A0, A1, -11., 27.), 2050., 2064., SWhite, SWhite, SWhite, BTop);
        }
    }

    for (int32 Corner = 0; Corner < 2; ++Corner)
    {
        const FVector2D C(Corner == 0 ? Round : Wide - Round, Round);
        const double Start = Corner == 0 ? UE_PI : 1.5 * UE_PI;
        constexpr int32 Segs = 9;
        for (int32 S = 0; S < 5; ++S)
        {
            const int32 B = BatchOf(FString::Printf(TEXT("corner%dq%d"), Corner, S));
            for (int32 G = 0; G < Segs; ++G)
            {
                const double A0 = Start + .5 * UE_PI * G / Segs, A1 = Start + .5 * UE_PI * (G + 1) / Segs;
                AddPrism(ELayer::Brick, RingPoly(C, A0, A1, Round, Round - 25.), Level[S], Level[S + 1] - Slab, SBrick, SBrick, SBrick, B, -1, 1, SRoomB);
                const double Top = S == 4 ? 2050. : Level[S + 1];
                AddPrism(ELayer::Plaster, RingPoly(C, A0, A1, Round + 4., Round), Level[S], Top, S == 0 ? SWall : STrim, SWall, SWall, B);
                for (int32 K = 0; S > 0 && K < 2; ++K) AddPrism(ELayer::Plaster, RingPoly(C, A0, A1, Round + 7., Round + 4.), Sill(S) - 34. - 18. * K, Sill(S) - 26. - 18. * K, SMint, SMint, SMint, B);
                if (S > 0) AddPrism(ELayer::Ledge, RingPoly(C, A0, A1, Round + 62., Round), Head(S) + 16., Head(S) + 29., STrim, STrim, SWhite, B);
                if (S == 4)
                {
                    AddPrism(ELayer::Brick, RingPoly(C, A0, A1, Round, Round - 20.), Level[5], 2050., SWall, SWall, SBrick, B);
                    AddPrism(ELayer::Ledge, RingPoly(C, A0, A1, Round + 11., Round - 27.), 2050., 2064., SWhite, SWhite, SWhite, B);
                }
            }
        }
    }

    const double Xs[5] = { 47., 600., 1200., 1800., Wide - 47. }, Ys[6] = { 47., 600., 1200., 1800., 2400., Long - 47. };
    auto Col = [&](int32 I, int32 J) { FVector2D P(Xs[I], Ys[J]); if (J == 0 && I == 0) P = FVector2D(86., 86.); if (J == 0 && I == 4) P = FVector2D(Wide - 86., 86.); return P; };
    for (int32 S = 0; S < 5; ++S)
    {
        const double L = Level[S], T = Level[S + 1] - Slab;
        for (int32 I = 0; I < 5; ++I)
            for (int32 J = 0; J < 6; ++J)
            {
                const int32 B = BatchOf(FString::Printf(TEXT("frame%dq%d"), S, J / 2));
                const FVector2D P = Col(I, J);
                AddBox(ELayer::Column, FVector(P.X - 20., P.Y - 20., L), FVector(P.X + 20., P.Y + 20., T), SConcrete, SConcrete, SConcrete, B);
                for (int32 Dir = 0; Dir < 2; ++Dir)
                {
                    if ((Dir == 0 && I == 4) || (Dir == 1 && J == 5)) continue;
                    const FVector2D Q = Dir == 0 ? Col(I + 1, J) : Col(I, J + 1), D = (Q - P).GetSafeNormal(), N(-D.Y, D.X);
                    const FVector2D E0 = P + D * 20.5, E1 = Q - D * 20.5;
                    AddPrism(ELayer::Beam, { E0 - N * 15., E1 - N * 15., E1 + N * 15., E0 + N * 15. }, T - 38., T, SConcrete, SConcrete, SWhite, B);
                }
            }
        for (int32 I = 0; I < 4; ++I)
            for (int32 J = 0; J < 5; ++J)
            {
                const double X0 = I * Bay, X1 = X0 + Bay, Y0 = J * Bay, Y1 = Y0 + Bay;
                TArray<FVector2D> Poly;
                if (J == 0 && (I == 0 || I == 3))
                {
                    const FVector2D C(I == 0 ? Round : Wide - Round, Round);
                    const double Start = I == 0 ? UE_PI : 1.5 * UE_PI;
                    if (I == 3) Poly.Add(FVector2D(X0, Y0));
                    for (int32 G = 0; G <= 9; ++G) { const double A = Start + .5 * UE_PI * G / 9.; Poly.Add(C + FVector2D(FMath::Cos(A), FMath::Sin(A)) * Round); }
                    if (I == 0) Poly.Add(FVector2D(X1, Y0));
                    Poly.Add(FVector2D(X1, Y1)); Poly.Add(FVector2D(X0, Y1));
                }
                else Poly = { FVector2D(X0, Y0), FVector2D(X1, Y0), FVector2D(X1, Y1), FVector2D(X0, Y1) };
                AddPrism(ELayer::Slab, Poly, T, Level[S + 1], SConcrete, S == 4 ? SConcrete : SFloor, SWhite, BatchOf(FString::Printf(TEXT("slab%dq%d"), S, J / 2)));
            }

        const int32 BIn = BatchOf(FString::Printf(TEXT("inner%d"), S)), BThings = BatchOf(FString::Printf(TEXT("things%d"), S));
        auto Inner = [&](double X0, double X1, double Y0, double Y1, double Z0, double Z1, uint8 Paint) { AddBox(ELayer::Inner, FVector(X0, Y0, Z0), FVector(X1, Y1, Z1), Paint, SBrick, SBrick, BIn); };
        for (int32 J = 1; J < 5; ++J)
            for (int32 K = 0; K < 2; ++K)
            {
                const double X = K == 0 ? 900. : 1500., Y0 = J * Bay, Door = Y0 + 250.;
                const uint8 Paint = Rooms[(J + S + K) % 3];
                Inner(X - 5., X + 5., Y0 + 7., Door, L, T, Paint);
                Inner(X - 5., X + 5., Door + 95., J == 4 ? Long - 25. : Y0 + Bay - 7., L, T, Paint);
                Inner(X - 5., X + 5., Door, Door + 95., L + 212., T, Paint);
            }
        for (int32 J = 1; J < 5; ++J)
        {
            const double Y = J * Bay;
            const uint8 Paint = Rooms[(J + S + 1) % 3];
            Inner(68., 578., Y - 6., Y + 6., L, T - 38., Paint); Inner(622., 900., Y - 6., Y + 6., L, T - 38., Paint);
            Inner(1500., 1778., Y - 6., Y + 6., L, T - 38., Paint); Inner(1822., Wide - 68., Y - 6., Y + 6., L, T - 38., Paint);
        }
        for (int32 I = 1; I < 4; ++I) Inner(I * Bay - 6., I * Bay + 6., 68., 578., L, T - 38., Rooms[(I + S) % 3]);
        if (S > 0)
            for (int32 Room = 0; Room < 13; ++Room)
            {

                const bool bFront = Room >= 9;
                const bool bEast = !bFront && Room >= 5;
                const double Bx = bFront ? (Room - 9) * Bay + 200. : bEast ? 1900. : 260., By = bFront ? 330. : (Room % 5) * Bay + 80.;
                if (!bFront && (Room % 5) == 0) continue;
                int32 Bed = AddBox(ELayer::Fit, FVector(Bx, By, L), FVector(Bx + 200., By + 160., L + 26.), SWood, SWood, SWood, BThings);
                AddBox(ELayer::Fit, FVector(Bx + 4., By + 4., L + 26.), FVector(Bx + 196., By + 156., L + 48.), Room % 2 ? SCloth : SWhite, Room % 2 ? SCloth : SRoomC, SWhite, BThings, Bed);
                AddBox(ELayer::Fit, FVector(Bx + 150., By + 14., L + 48.), FVector(Bx + 192., By + 146., L + 60.), SWhite, SWhite, SWhite, BThings, Bed);
                AddBox(ELayer::Fit, FVector(Bx + 200., By - 6., L), FVector(Bx + 206., By + 166., L + 105.), SWood, SWood, SWood, BThings, Bed);
                if (!bFront) AddBox(ELayer::Fit, FVector(bEast ? 1540. : 740., By + 300., L), FVector(bEast ? 1600. : 800., By + 430., L + 205.), SWood, SWood, SWood, BThings);
                AddBox(ELayer::Fit, FVector(Bx + 40., By + 220., L), FVector(Bx + 110., By + 290., L + 72.), SWood, SWood, SWood, BThings);
            }
    }

    const int32 BFront = BatchOf(TEXT("front"));
    for (int32 S = 1; S <= 5; ++S)
    {
        const double L = Level[S], T = S == 5 ? 2330. : Level[S + 1];
        AddBox(ELayer::Brick, FVector(1142., -52., L), FVector(1258., 1., T), STrim, SWhite, SWhite, BFront);
        if (S < 5) { AddBox(ELayer::Brick, FVector(1100., -30., L), FVector(1142., 1., T), SWhite, SWhite, SWhite, BFront); AddBox(ELayer::Brick, FVector(1258., -30., L), FVector(1300., 1., T), SWhite, SWhite, SWhite, BFront); }
        else { AddBox(ELayer::Brick, FVector(1100., -30., L), FVector(1142., 1., 2210.), SWhite, SWhite, SWhite, BFront); AddBox(ELayer::Brick, FVector(1258., -30., L), FVector(1300., 1., 2210.), SWhite, SWhite, SWhite, BFront); }
    }
    AddBox(ELayer::Ledge, FVector(660., -260., 352.), FVector(1200., 0., 376.), STrim, SConcrete, SWhite, BFront);
    AddBox(ELayer::Ledge, FVector(1200., -260., 352.), FVector(1740., 0., 376.), STrim, SConcrete, SWhite, BFront);

    const int32 BRoof = BatchOf(TEXT("roof"));
    const double R0 = Level[5];
    auto House = [&](double X0, double X1, double Y0, double Y1, double Z0, double Z1, double Thick, uint8 Out, double Panel)
    {
        for (int32 K = 0; K < 2; ++K)
        {
            const double Y = K == 0 ? Y0 : Y1 - Thick;
            const int32 N = FMath::Max(1, FMath::RoundToInt32((X1 - X0) / Panel));
            for (int32 I = 0; I < N; ++I) AddBox(ELayer::Brick, FVector(FMath::Lerp(X0, X1, double(I) / N), Y, Z0), FVector(FMath::Lerp(X0, X1, double(I + 1) / N), Y + Thick, Z1), Out, Out, SBrick, BRoof);
            const double X = K == 0 ? X0 : X1 - Thick;
            const int32 M = FMath::Max(1, FMath::RoundToInt32((Y1 - Y0 - 2. * Thick) / Panel));
            for (int32 I = 0; I < M; ++I) AddBox(ELayer::Brick, FVector(X, FMath::Lerp(Y0 + Thick, Y1 - Thick, double(I) / M), Z0), FVector(X + Thick, FMath::Lerp(Y0 + Thick, Y1 - Thick, double(I + 1) / M), Z1), Out, Out, SBrick, BRoof);
        }
        AddBox(ELayer::Ledge, FVector(X0 - 14., Y0 - 14., Z1), FVector(X1 + 14., Y1 + 14., Z1 + 16.), SWhite, SConcrete, SWhite, BRoof);
    };
    House(620., 1780., 900., 2680., R0, 2230., 20., SWall, 300.);
    House(1822., 2232., 168., 640., R0, 2520., 20., SWall, 240.);
    House(1892., 2162., 238., 570., 2536., 2650., 16., STrim, 170.);
    for (int32 I = 0; I < 3; ++I)
    {
        AddBox(ELayer::Brick, FVector(1887. + I * 120., 150., R0), FVector(1927. + I * 120., 169., 2500.), STrim, SWhite, STrim, BRoof);
        AddBox(ELayer::Brick, FVector(1803., 264. + I * 120., R0), FVector(1823., 304. + I * 120., 2500.), STrim, SWhite, STrim, BRoof);
    }
    for (int32 I = 0; I < 4; ++I) AddBox(ELayer::Fit, FVector(180. + (I % 2) * 210., 900. + I * 420., R0), FVector(320. + (I % 2) * 210., 1050. + I * 420., R0 + 95.), SFrame, SFrame, SFrame, BRoof);
    DesignDetails();
}

bool PalmClipLook();
void UPalmHotelNew::DressRoom(UPrimitiveComponent* Card, bool bDark, uint32 Hash, int32 Window)
{
    if (PalmClipLook()) UPalmPackPaint::Dress(Card, TEXT("look_heap"), bDark ? FString(TEXT("GlowDark")) : FString::Printf(TEXT("Glow%d"), int32((Hash >> 19) % 6u)));
    else UPalmPackPaint::Dress(Card, TEXT("look_rooms"), FString::Printf(TEXT("%s%d"), bDark ? TEXT("Dark") : TEXT("Glow"), Window % 8));
}
FString UPalmHotelNew::SlotPath(int32 S) const { return S > SGlass ? FString() : FString::Printf(TEXT("/Game/PalmHeat/HotelNew/%s.%s"), SlotNames[S], SlotNames[S]); }
FString UPalmHotelNew::Build(const FTransform& BlockToWorld)
{

    return BuildAt(FTransform(FRotator(0., BlockToWorld.Rotator().Yaw + 90., 0.), BlockToWorld.TransformPosition(FVector(0., -.5 * Wide, 0.))));
}
FString UPalmHotelNew::BuildAt(const FTransform& Place)
{
    Clear();
    UWorld* World = GetWorld();
    if (!World) return TEXT("no world");
    const double Start = FPlatformTime::Seconds();
    Slots.Reset();
    int32 Missing = 0;
    for (int32 S = 0; S < SCount; ++S)
    {
        const FString Path = SlotPath(S);
        UMaterialInterface* M = Path.IsEmpty() ? nullptr : LoadObject<UMaterialInterface>(nullptr, *Path);
        if (!M && !Path.IsEmpty()) ++Missing;
        Slots.Add(M);
    }
    ToWorld = Place;
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    Params.ObjectFlags |= RF_Transient;
    Holder = World->SpawnActor<AActor>(AActor::StaticClass(), ToWorld, Params);
    if (!Holder) return TEXT("no actor");
    Holder->Tags.Add(HolderTag());
    USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("HotelNewRoot"));
    Root->SetMobility(EComponentMobility::Movable);
    Holder->SetRootComponent(Root);
    Root->SetWorldTransform(ToWorld);
    Root->RegisterComponent();
    Rng.Initialize(20261221);
    Limit = 1.;
    Design();
    const int32 Elements = Pieces.Num();
    Connect();
    Weigh();
    int32 Weak = 0;
    FString First;
    for (int32 I = 0; I < Pieces.Num(); ++I)
        if (Pieces[I].Cost > .45)
        {
            if (++Weak <= 6) First += FString::Printf(TEXT(" [layer %d at %.0f,%.0f,%.0f cost %.2f]"), int32(Pieces[I].Layer), Pieces[I].C.X, Pieces[I].C.Y, Pieces[I].C.Z, FMath::Min(Pieces[I].Cost, 99.));
            Pieces[I].bAnchor = Pieces[I].bAnchor || Pieces[I].Cost > 1.e8;
        }

    if (int32 Dump = 0; FParse::Value(FCommandLine::Get(), TEXT("-PalmHotelDump="), Dump) && Dump != 0)
    {
        TArray<FString> NameOf; NameOf.SetNum(Batches.Num());
        for (const auto& B : BatchNames) if (NameOf.IsValidIndex(B.Value)) NameOf[B.Value] = B.Key;
        FString Text = FString::Printf(TEXT("H %.3f %.3f %.3f %.4f\n"), ToWorld.GetLocation().X, ToWorld.GetLocation().Y, ToWorld.GetLocation().Z, ToWorld.Rotator().Yaw);
        for (const FPiece& P : Pieces)
        {
            Text += FString::Printf(TEXT("P %d %s\n"), int32(P.Layer), NameOf.IsValidIndex(P.Batch) && !NameOf[P.Batch].IsEmpty() ? *NameOf[P.Batch].Replace(TEXT(" "), TEXT("_")) : TEXT("-"));
            for (int32 K = 0; K < P.Parts.Num(); ++K)
                for (const FFace& F : P.Parts[K].F)
                {
                    Text += FString::Printf(TEXT("F %d %d"), K, int32(F.Slot));
                    for (const FVector& V : F.P) Text += FString::Printf(TEXT(" %.2f %.2f %.2f"), V.X, V.Y, V.Z);
                    Text += TEXT("\n");
                }
        }
        FFileHelper::SaveStringToFile(Text, *(FPaths::ProjectSavedDir() / TEXT("MakingOf") / HolderTag().ToString() + TEXT(".txt")));
        UE_LOG(LogTemp, Display, TEXT("PALM_DUMP %s pieces=%d"), *HolderTag().ToString(), Pieces.Num());
    }
    RebuildDirty();

    const uint8 CrumbSlots[4] = { SDebris, SBrick, SWhite, SGlass };
    for (int32 K = 0; K < 4; ++K)
    {
        FPiece Stone;
        FPart Part;
        const double H = K == 3 ? .6 : 5.;
        const FVector E(5., 5., H);
        for (int32 A = 0; A < 3; ++A)
            for (int32 Sgn = -1; Sgn <= 1; Sgn += 2)
            {
                FVector N = FVector::ZeroVector; N[A] = Sgn;
                FVector U = FVector::ZeroVector, V = FVector::ZeroVector; U[(A + 1) % 3] = E[(A + 1) % 3]; V[(A + 2) % 3] = E[(A + 2) % 3] * Sgn;
                FFace& F = Part.F.AddDefaulted_GetRef();
                const FVector C = N * E[A];
                F.P = { C - U - V, C + U - V, C + U + V, C - U + V };
                F.N = N; F.Slot = CrumbSlots[K];
            }
        FRandomStream Own(77 + K);
        for (int32 Cut = 0; Cut < (K == 3 ? 3 : 9); ++Cut)
        {
            FVector N = Own.VRand();
            if (K == 3) { N.Z = 0.; N.Normalize(); }
            Clip(Part, N, Own.FRandRange(3.2f, 5.f), CrumbSlots[K]);
        }
        Stone.Parts.Add(Part);
        Stone.Layer = ELayer::Fit;
        Refresh(Stone);
        FPalmHNMesh Out;
        Emit(Out, Stone, FVector::ZeroVector, K == 3 ? 0.f : .25f, false);
        UStaticMesh* Mesh = Finish(Out);
        UInstancedStaticMeshComponent* Part2 = NewObject<UInstancedStaticMeshComponent>(Holder);
        Part2->SetMobility(EComponentMobility::Movable);
        Part2->SetStaticMesh(Mesh);
        Part2->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part2->SetCanEverAffectNavigation(false);
        Part2->SetCastShadow(K != 3);
        Part2->SetVisibleInRayTracing(false);
        Part2->SetCullDistances(6000, 8000);        // the largest is 15 cm: two pixels at that distance
        Part2->SetupAttachment(Root);
        Part2->SetUsingAbsoluteLocation(true); Part2->SetUsingAbsoluteRotation(true);
        Part2->SetWorldTransform(FTransform::Identity);
        Part2->RegisterComponent();
        CrumbParts.Add(Part2);
    }
    UMaterialInterface* DustSkin = LoadObject<UMaterialInterface>(nullptr, OpenToCars() ? TEXT("/Game/PalmHeat/HotelNew/M_LB_Dust.M_LB_Dust") : TEXT("/Game/PalmHeat/HotelNew/M_HN_Dust.M_HN_Dust"));
    Cloud.Start(Holder, DustSkin);
    bBuilt = true;
    const FString Result = FString::Printf(TEXT("state=on elements=%d batches=%d cards=%d missing_materials=%d weak=%d%s dust=%d at=(%.0f,%.0f,%.1f) yaw=%.0f ms=%.0f"), Elements, Batches.Num(), Cards.Num(), Missing, Weak, *First,
        DustSkin ? 1 : 0, ToWorld.GetLocation().X, ToWorld.GetLocation().Y, ToWorld.GetLocation().Z, ToWorld.Rotator().Yaw, (FPlatformTime::Seconds() - Start) * 1000.);
    UE_LOG(LogTemp, Display, TEXT("PALM_HOTELNEW %s"), *Result);
    return Result;
}

void UPalmHotelNew::Clear()
{
    if (Makes(this)) { Walls->Task.Wait(); Walls.Reset(); }
    Cloud.Clear();
    if (Holder) Holder->Destroy();
    Holder = nullptr;
    Pieces.Reset(); Batches.Reset(); BatchNames.Reset(); Cubes.Reset(); Bodies.Reset(); Heaps.Reset(); ToPile.Reset(); Falls.Reset(); Coming.Reset(); Hits.Reset(); Small.Reset(); Cracks.Reset(); PuffsToCome.Reset(); Grid.Reset();
    CrumbParts.Reset(); OldCrumbs.Reset(); Cards.Reset(); CrackPart = nullptr; BarPart = nullptr;
    bBuilt = bAwake = false; Splits = MadeBodies = PuffsMade = NextStep = 0; GroundBatch = -1;
}

bool UPalmHotelNew::Clip(FPart& Part, const FVector& N, double D, uint8 Slot) const
{
    double Lo = 1.e30, Hi = -1.e30;
    for (const FFace& F : Part.F) for (const FVector& V : F.P) { const double S = FVector::DotProduct(N, V) - D; Lo = FMath::Min(Lo, S); Hi = FMath::Max(Hi, S); }
    if (Hi <= 1.e-6) return true;
    if (Lo >= -1.e-6) { Part.F.Reset(); return false; }
    TArray<FVector, TInlineAllocator<32>> Cap, Out;         // on the stack: this is done some hundred thousand times for one hit
    TArray<double, TInlineAllocator<32>> Beyond;
    for (int32 I = Part.F.Num() - 1; I >= 0; --I)
    {
        FFace& F = Part.F[I];
        const int32 Count = F.P.Num();
        double Most = -1.e30;
        Beyond.Reset();
        for (const FVector& V : F.P) Most = FMath::Max(Most, Beyond.Add_GetRef(FVector::DotProduct(N, V) - D));
        if (Most < 0.) continue;        // the plane does not come near this face
        Out.Reset();
        for (int32 K = 0; K < Count; ++K)
        {
            const int32 Next = K + 1 < Count ? K + 1 : 0;
            const FVector& A = F.P[K];
            const FVector& B = F.P[Next];
            const double Da = Beyond[K], Db = Beyond[Next];
            if (Da <= 0.) Out.Add(A);
            if ((Da < 0. && Db > 0.) || (Da > 0. && Db < 0.))
            {

                const bool bFlip = A.X < B.X || (A.X == B.X && (A.Y < B.Y || (A.Y == B.Y && A.Z < B.Z)));
                const FVector& P = bFlip ? A : B; const FVector& Q = bFlip ? B : A;
                const double Dp = bFlip ? Da : Db, Dq = bFlip ? Db : Da;
                const FVector X = P + (Q - P) * (Dp / (Dp - Dq));
                Out.Add(X); Cap.Add(X);
            }
            else if (Da == 0.) Cap.Add(A);
        }
        if (Out.Num() < 3 || PolyArea(Out) < 1.e-3) Part.F.RemoveAt(I);
        else { F.P.Reset(); F.P.Append(Out); }
    }
    if (Cap.Num() >= 3)
    {
        FVector C = Middle(Cap), U, V;
        N.FindBestAxisVectors(U, V);
        V = FVector::CrossProduct(N, U).GetSafeNormal();
        TArray<TPair<double, FVector>, TInlineAllocator<32>> Ring;
        for (const FVector& P : Cap) Ring.Emplace(FMath::Atan2(FVector::DotProduct(P - C, V), FVector::DotProduct(P - C, U)), P);
        Ring.Sort([](const TPair<double, FVector>& A, const TPair<double, FVector>& B) { return A.Key < B.Key; });
        TArray<FVector> Clean;
        for (const TPair<double, FVector>& P : Ring) if (!Clean.Num() || FVector::DistSquared(P.Value, Clean.Last()) > 1.e-4) Clean.Add(P.Value);
        while (Clean.Num() > 1 && FVector::DistSquared(Clean[0], Clean.Last()) <= 1.e-4) Clean.Pop();
        if (Clean.Num() >= 3 && PolyArea(Clean) > 1.e-3) { FFace& F = Part.F.AddDefaulted_GetRef(); F.P = MoveTemp(Clean); F.N = N; F.Slot = Slot; F.bCut = true; }
    }
    return Part.F.Num() >= 4;
}

// The sites that are the nearest one to some point of the box, and a few more. No other has a share in what lies inside it, nor an edge there:
// the nearest site of any point of a ball is no further from the middle than the middle's own nearest and the ball's width.
static void NearestIn(const FBox& Box, TConstArrayView<int32> Of, const TArray<FVector>& Sites, TBitArray<>& Is)
{
    const FVector C = Box.GetCenter(), E = Box.GetExtent();
    const double R = E.Size();
    TArray<double, TInlineAllocator<128>> Away;
    double Least = TNumericLimits<double>::Max();
    for (int32 S : Of) Least = FMath::Min(Least, Away.Add_GetRef(FVector::Dist(Sites[S], C)));
    TArray<int32, TInlineAllocator<128>> Left;
    for (int32 K = 0; K < Of.Num(); ++K) if (Away[K] <= Least + 2. * R + .01) Left.Add(Of[K]);
    if (Left.Num() < 4 || R < 14.) { for (int32 S : Left) Is[S] = true; return; }
    const int32 A = E.X >= E.Y ? (E.X >= E.Z ? 0 : 2) : (E.Y >= E.Z ? 1 : 2);
    FBox Low = Box, High = Box;
    Low.Max[A] = High.Min[A] = C[A];
    NearestIn(Low, Left, Sites, Is);
    NearestIn(High, Left, Sites, Is);
}

void UPalmHotelNew::Fracture(const TArray<int32>& Which, ELayer Layer, TFunctionRef<double(const FVector&)> SizeAt, int32 MostSites, TArray<int32>& Made)
{
    if (Which.Num() == 0) return;
    Hung(this, true);
    const double Start = FPlatformTime::Seconds();

    TArray<FVector> Sites;
    TArray<double> Sizes;
    double Tries = 0.;
    TArray<double> Share;
    FBox Room(ForceInit);
    for (int32 Index : Which)
    {
        double Sum = 0.;
        Room += Pieces[Index].Box;
        for (const FPart& Part : Pieces[Index].Parts)
        {
            const FVector E = Part.Box.GetSize();
            const double Thin = E.GetMin(), Smallest = FMath::Max(8., SizeAt(Part.C)), A = E.X * E.Y * E.Z / FMath::Max(Thin, 1.);
            Sum += A / (Smallest * Smallest) * FMath::Max(1., Thin / Smallest) * 22. + 6.;
        }
        Share.Add(Sum);
        Tries += Sum;
    }
    const double Scale = Tries > 90000. ? 90000. / Tries : 1.;
    constexpr double NearCell = 90.;
    auto Key = [](const FVector& P) { return FIntVector(FMath::FloorToInt32(P.X / NearCell), FMath::FloorToInt32(P.Y / NearCell), FMath::FloorToInt32(P.Z / NearCell)); };
    const FIntVector First = Key(Room.Min), Cells = Key(Room.Max) - First + FIntVector(1);
    TArray<int32> Newest, Older;        // the sites of a cell are a chain: its newest, and for each site the one before it
    Newest.Init(-1, Cells.X * Cells.Y * Cells.Z);
    for (int32 W = 0; W < Which.Num() && Sites.Num() < MostSites; ++W)
    {
        const FPiece& Piece = Pieces[Which[W]];
        for (const FPart& Part : Piece.Parts)
        {
            const FVector E = Part.Box.GetSize();
            const int32 Thin = E.X <= E.Y ? (E.X <= E.Z ? 0 : 2) : (E.Y <= E.Z ? 1 : 2);
            const int32 Count = FMath::CeilToInt32(Share[W] * Scale / Piece.Parts.Num());
            for (int32 T = 0; T < Count && Sites.Num() < MostSites; ++T)
            {
                FVector P;
                for (int32 A = 0; A < 3; ++A) P[A] = Part.Box.Min[A] + E[A] * Rng.FRand();
                const double Mean = SizeAt(P);
                if (E[Thin] < Mean * .9) P[Thin] = Part.Box.Min[Thin] + E[Thin] * (.5 + .26 * (Rng.FRand() - .5));
                const double G = (Rng.FRand() + Rng.FRand() + Rng.FRand() - 1.5) * 1.9;
                const double Mine = FMath::Clamp(Mean * FMath::Exp(G), 9., 320.);
                bool bFree = true;
                const FIntVector K = Key(P) - First;
                const int32 Out = FMath::CeilToInt32(Mine / NearCell);
                for (int32 Z = FMath::Max(0, K.Z - Out); Z <= FMath::Min(Cells.Z - 1, K.Z + Out) && bFree; ++Z)
                    for (int32 Y = FMath::Max(0, K.Y - Out); Y <= FMath::Min(Cells.Y - 1, K.Y + Out) && bFree; ++Y)
                        for (int32 X = FMath::Max(0, K.X - Out); X <= FMath::Min(Cells.X - 1, K.X + Out) && bFree; ++X)
                            for (int32 S = Newest[X + Cells.X * (Y + Cells.Y * Z)]; S >= 0 && bFree; S = Older[S])
                                bFree = FVector::DistSquared(Sites[S], P) >= FMath::Square(.42 * (Mine + Sizes[S]));
                if (!bFree) continue;
                int32& Last = Newest[K.X + Cells.X * (K.Y + Cells.Y * K.Z)];
                Older.Add(Last); Last = Sites.Num();
                Sites.Add(P); Sizes.Add(Mine);
            }
        }
    }
    if (Sites.Num() < 2) return;

    const double Sown = FPlatformTime::Seconds();
    struct FBit { int32 Site; int32 From; FPart Part; };
    TArray<TArray<FBit>> Bits;
    Bits.SetNum(Which.Num());
    TArray<int32> All;
    for (int32 S = 0; S < Sites.Num(); ++S) All.Add(S);
    const uint8 Inside = CutSlot(Layer);
    ParallelFor(Which.Num(), [&](int32 W)
    {
        const FPiece& Piece = Pieces[Which[W]];
        TArray<int32> Mine;
        for (int32 Q = 0; Q < Piece.Parts.Num(); ++Q)
        {
            const FPart& Whole = Piece.Parts[Q];
            TBitArray<> Is(false, Sites.Num());
            NearestIn(Whole.Box, All, Sites, Is);
            Mine.Reset();
            for (TConstSetBitIterator<> It(Is); It; ++It) Mine.Add(It.GetIndex());
            // The front of a house is one board with hundreds of sites: these too are shared out among the threads.
            TArray<FPart> Cuts;
            Cuts.SetNum(Mine.Num());
            ParallelFor(Mine.Num(), [&](int32 M)
            {
                const int32 S = Mine[M];
                // The nearest first, and only as many as are asked for: some twenty-five of up to fifteen hundred. To sort them all, for every site, was most of the long frame of a hit.
                TArray<TPair<double, int32>> Around;
                Around.Reserve(Mine.Num());
                for (int32 J : Mine) if (J != S) Around.Emplace(FVector::DistSquared(Sites[S], Sites[J]), J);
                const auto Nearer = [](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key < B.Key; };
                Around.Heapify(Nearer);
                FPart Part = Whole;
                FVector C = FVector::ZeroVector;    // a ball around what is left of it, and how far that still reaches from the site
                double R = 0., Far = 0.;
                const auto Look = [&]
                {
                    int32 Count = 0;
                    C = FVector::ZeroVector; R = Far = 0.;
                    for (const FFace& F : Part.F) for (const FVector& V : F.P) { C += V; ++Count; }
                    C /= double(FMath::Max(1, Count));
                    for (const FFace& F : Part.F) for (const FVector& V : F.P) { R = FMath::Max(R, FVector::DistSquared(V, C)); Far = FMath::Max(Far, FVector::DistSquared(V, Sites[S])); }
                    R = FMath::Sqrt(R);
                };
                Look();
                bool bLeft = true;
                while (Around.Num() && Around.HeapTop().Key * .25 <= Far)
                {
                    TPair<double, int32> Other;
                    Around.HeapPop(Other, Nearer, EAllowShrinking::No);
                    const FVector N = (Sites[Other.Value] - Sites[S]).GetSafeNormal();
                    const double D = FVector::DotProduct(N, .5 * (Sites[Other.Value] + Sites[S])), Off = FVector::DotProduct(N, C) - D;
                    if (Off + R <= 0.) continue;
                    if (Off - R >= 0. || !Clip(Part, N, D, Inside)) { bLeft = false; break; }
                    Look();
                }
                if (!bLeft) return;
                Measure(Part);
                Cuts[M] = MoveTemp(Part);
            }, Mine.Num() < 30 ? EParallelForFlags::ForceSingleThread : EParallelForFlags::Unbalanced);
            TArray<FBit> Got;
            double Vol = 0.;
            for (int32 M = 0; M < Mine.Num(); ++M)
            {
                Vol += Cuts[M].Vol;
                if (Cuts[M].Vol >= 2.) Got.Add({ Mine[M], W, MoveTemp(Cuts[M]) });
            }
            if (Vol < Whole.Vol * .9) { Got.Reset(); Got.Add({ -1 - (W * 64 + Q), W, Whole }); }
            Bits[W].Append(MoveTemp(Got));
        }
    }, EParallelForFlags::Unbalanced);
    const double Clipped = FPlatformTime::Seconds();

    TMap<int32, TArray<FBit*>> BySite;
    for (TArray<FBit>& L : Bits) for (FBit& B : L) BySite.FindOrAdd(B.Site).Add(&B);
    for (TPair<int32, TArray<FBit*>>& Row : BySite)
    {
        TArray<FBit*>& L = Row.Value;
        TArray<int32> Group;
        for (int32 I = 0; I < L.Num(); ++I) Group.Add(I);
        for (int32 Round2 = 0; Round2 < 3; ++Round2)
            for (int32 I = 0; I < L.Num(); ++I) for (int32 J = I + 1; J < L.Num(); ++J)
                if (Group[I] != Group[J] && L[I]->Part.Box.ExpandBy(.4).Intersect(L[J]->Part.Box)) { const int32 A = FMath::Min(Group[I], Group[J]), B = FMath::Max(Group[I], Group[J]); for (int32& G : Group) if (G == B) G = A; }
        for (int32 G = 0; G < L.Num(); ++G)
        {
            FPiece New;
            const FPiece* From = nullptr;
            double Best = 0.;
            for (int32 I = 0; I < L.Num(); ++I) if (Group[I] == G) { const FPiece& Old = Pieces[Which[L[I]->From]]; if (!From || L[I]->Part.Vol > Best) { From = &Old; Best = L[I]->Part.Vol; } New.bAnchor |= Old.bAnchor && L[I]->Part.Box.Min.Z <= 1.; New.Parts.Add(MoveTemp(L[I]->Part)); }
            if (!From) continue;
            New.Layer = Layer; New.Card = From->Card; New.Cost = From->Cost; New.bCut = true;
            Refresh(New);
            New.Batch = From->Batch == GroundBatch || From->bCut ? From->Batch : CubeOf(New.C);      // cut again, it stays where it is: another cube may be made later than its own
            const int32 Index = Pieces.Add(MoveTemp(New));
            Batches[Pieces[Index].Batch].Pieces.Add(Index);
            Batches[Pieces[Index].Batch].bDirty = true;
            Made.Add(Index);
            if (!CVarHotelNewPace.GetValueOnGameThread()) continue;
            // In the list of what is where from now on: the crumbs of this hit set out before Connect makes that list anew.
            const FVector Least = Pieces[Index].Box.Min / Cell, Most = Pieces[Index].Box.Max / Cell;
            for (int32 X = FMath::FloorToInt32(Least.X); X <= FMath::FloorToInt32(Most.X); ++X)
                for (int32 Y = FMath::FloorToInt32(Least.Y); Y <= FMath::FloorToInt32(Most.Y); ++Y)
                    for (int32 Z = FMath::FloorToInt32(Least.Z); Z <= FMath::FloorToInt32(Most.Z); ++Z) Grid.FindOrAdd(FIntVector(X, Y, Z)).Add(Index);
        }
    }
    for (int32 Index : Which)
    {
        FPiece& Old = Pieces[Index];
        Old.State = EState::Gone;
        Batches[Old.Batch].bDirty = true;
        Batches[Old.Batch].Pieces.RemoveSwap(Index);
        Old.Parts.Reset(); Old.Links.Reset(); Old.Solid.Reset();
    }
    Took.Sites += Sown - Start; Took.Clip += Clipped - Sown; Took.Join += FPlatformTime::Seconds() - Clipped;
}

static bool Apart(const FPart& A, const FPart& B)
{
    for (int32 Way = 0; Way < 2; ++Way)
    {
        const FPart& P = Way ? B : A; const FPart& Q = Way ? A : B;
        for (const FFace& F : P.F)
        {
            double Least = 1.e9;
            for (const FFace& G : Q.F) { for (const FVector& V : G.P) Least = FMath::Min(Least, FVector::DotProduct(F.N, V - F.P[0])); if (Least < 1.5) break; }
            if (Least >= 1.5) return true;
        }
    }
    return false;
}
void UPalmHotelNew::Connect()
{
    Grid.Reset();
    auto Cells = [](const FBox& B, FIntVector& A, FIntVector& Z) { A = FIntVector(FMath::FloorToInt32(B.Min.X / Cell), FMath::FloorToInt32(B.Min.Y / Cell), FMath::FloorToInt32(B.Min.Z / Cell)); Z = FIntVector(FMath::FloorToInt32(B.Max.X / Cell), FMath::FloorToInt32(B.Max.Y / Cell), FMath::FloorToInt32(B.Max.Z / Cell)); };
    constexpr double Eps = 1.3;
    for (int32 I = 0; I < Pieces.Num(); ++I)
    {
        FPiece& P = Pieces[I];
        P.Links.Reset();
        if (P.State != EState::Stands) continue;
        FIntVector A, Z;
        Cells(P.Box.ExpandBy(Eps), A, Z);
        for (int32 X = A.X; X <= Z.X; ++X) for (int32 Y = A.Y; Y <= Z.Y; ++Y) for (int32 K = A.Z; K <= Z.Z; ++K) Grid.FindOrAdd(FIntVector(X, Y, K)).Add(I);
    }
    // Cell by cell on all threads, and written down in the order of the cells, as one thread would have done it.
    struct FTie { int32 A, B; FVector At; double Area; };
    TArray<const TPair<FIntVector, TArray<int32>>*> Rows;
    for (const TPair<FIntVector, TArray<int32>>& Row : Grid) Rows.Add(&Row);
    TArray<TArray<FTie>> Ties;
    Ties.SetNum(Rows.Num());
    ParallelFor(Rows.Num(), [&](int32 R)
    {
        const TPair<FIntVector, TArray<int32>>& Row = *Rows[R];
        for (int32 I = 0; I < Row.Value.Num(); ++I)
            for (int32 J = I + 1; J < Row.Value.Num(); ++J)
            {
                const int32 Ia = Row.Value[I], Ib = Row.Value[J];
                const FPiece& P = Pieces[Ia]; const FPiece& Q = Pieces[Ib];
                const FBox Pb = P.Box.ExpandBy(Eps), Qb = Q.Box.ExpandBy(Eps);
                if (!Pb.Intersect(Qb)) continue;
                FIntVector A, B, T;
                Cells(Pb, A, T); Cells(Qb, B, T);
                if (Row.Key != FIntVector(FMath::Max(A.X, B.X), FMath::Max(A.Y, B.Y), FMath::Max(A.Z, B.Z))) continue;
                FBox O(ForceInit);
                double Area = 0.;
                for (const FPart& Pa : P.Parts) for (const FPart& Qa : Q.Parts)
                {
                    const FBox X = Pa.Box.ExpandBy(Eps);
                    const FBox Y = Qa.Box.ExpandBy(Eps);
                    if (!X.Intersect(Y)) continue;
                    const FBox M = X.Overlap(Y);
                    const FVector E = M.GetSize();
                    if (E.X + E.Y + E.Z - E.GetMin() - E.GetMax() < 3.4 || Apart(Pa, Qa)) continue;
                    Area += E.X * E.Y * E.Z / FMath::Max(.5, E.GetMin());
                    O += M;
                }
                if (O.IsValid && Area >= 12.) Ties[R].Add({ Ia, Ib, O.GetCenter(), Area });
            }
    }, EParallelForFlags::Unbalanced);
    for (const TArray<FTie>& Row : Ties)
        for (const FTie& T : Row)
        {
            Pieces[T.A].Links.Add({ T.B, T.At, T.Area });
            Pieces[T.B].Links.Add({ T.A, T.At, T.Area });
        }
}

namespace
{

double Carry(const FPiece& A, const FPiece& B, const FVector& At)
{
    const double Flat = FVector::Dist2D(A.C, B.C);
    const bool bUnder = At.Z < B.C.Z - .2 * B.Box.GetExtent().Z, bOver = At.Z > B.C.Z + .2 * B.Box.GetExtent().Z;
    const ELayer L = A.Layer;
    constexpr double No = 1.e6;
    switch (B.Layer)
    {
    case ELayer::Column:
        if (L == ELayer::Column) return bUnder ? .01 : bOver ? .3 : .1;
        if (L == ELayer::Slab) return bUnder ? .02 : .3;
        if (L == ELayer::Beam) return .15;
        return No;
    case ELayer::Beam:
        if (L == ELayer::Column) return 0.;
        if (L == ELayer::Beam) return Flat / 700.;
        if (L == ELayer::Slab) return .3;
        if (Is(L, { ELayer::Brick, ELayer::Inner })) return bUnder ? .3 : No;
        return No;
    case ELayer::Slab:
        if (L == ELayer::Column) return bUnder ? 0. : .5;
        if (L == ELayer::Beam) return .02;
        if (L == ELayer::Slab) return Flat / 330.;
        if (Is(L, { ELayer::Brick, ELayer::Inner })) return bUnder ? .25 : No;
        return No;
    case ELayer::Brick: case ELayer::Inner:
        if (Is(L, { ELayer::Brick, ELayer::Inner })) return bUnder ? .02 : bOver ? .25 + Flat / 200. : .03 + Flat / 160.;
        if (Is(L, { ELayer::Slab, ELayer::Beam, ELayer::Ledge })) return bUnder ? .02 : bOver ? .3 : .1;
        if (L == ELayer::Column) return .12;
        return No;
    case ELayer::Ledge:
        if (L == ELayer::Ledge) return .05 + Flat / 220.;
        if (Is(L, { ELayer::Brick, ELayer::Inner, ELayer::Slab, ELayer::Beam })) return .05;
        return No;
    case ELayer::Plaster:
        if (L == ELayer::Plaster) return .12 + Flat / 110.;
        if (Is(L, { ELayer::Glass, ELayer::Fit })) return No;
        return .04;
    case ELayer::Glass:
        return L == ELayer::Fit ? .02 : L == ELayer::Glass ? .1 : Is(L, { ELayer::Brick, ELayer::Plaster }) ? .05 : No;
    default:
        if (L == ELayer::Glass) return No;
        return L == ELayer::Plaster ? .3 : .04;
    }
}
}

void UPalmHotelNew::Weigh()
{
    for (FPiece& P : Pieces) P.Cost = P.State == EState::Stands && P.bAnchor ? 0. : 1.e9;
    bool bMoved = true;
    for (int32 Pass = 0; Pass < 160 && bMoved; ++Pass)
    {
        bMoved = false;
        for (int32 Step = 0; Step < Pieces.Num(); ++Step)
        {
            FPiece& B = Pieces[Pass % 2 ? Pieces.Num() - 1 - Step : Step];
            if (B.State != EState::Stands || B.bAnchor) continue;
            double Best = 1.e9;
            if (!B.bCut && B.Layer == ELayer::Beam)
            {

                const FVector E = B.Box.GetExtent();
                const int32 Ax = E.X > E.Y ? 0 : 1;
                double End[2] = { 1.e9, 1.e9 };
                for (const FLink& L : B.Links)
                {
                    const FPiece& A = Pieces[L.To];
                    const double T = (L.At[Ax] - B.C[Ax]) / FMath::Max(1., E[Ax]);
                    if (FMath::Abs(T) < .55 || !Is(A.Layer, { ELayer::Column, ELayer::Beam, ELayer::Slab })) continue;
                    double& Mine = End[T > 0. ? 1 : 0];
                    Mine = FMath::Min(Mine, A.Cost + (A.Layer == ELayer::Column ? 0. : .3));
                }
                Best = FMath::Min(FMath::Max(End[0], End[1]), FMath::Min(End[0], End[1]) + .75);
            }
            else if (!B.bCut && B.Layer == ELayer::Slab)
            {
                double Corner[4] = { 1.e9, 1.e9, 1.e9, 1.e9 };
                for (const FLink& L : B.Links)
                {
                    const FPiece& A = Pieces[L.To];
                    const bool bUnder = A.C.Z < B.C.Z - 5.;
                    if (!bUnder && A.Layer != ELayer::Slab) continue;
                    const double C = A.Cost + (A.Layer == ELayer::Column ? 0. : A.Layer == ELayer::Beam ? .04 : A.Layer == ELayer::Slab ? .3 : Is(A.Layer, { ELayer::Brick, ELayer::Inner }) ? .22 : 1.e6);
                    for (int32 K = 0; K < 4; ++K)
                    {
                        const double Dx = FMath::Max(0., FMath::Abs((K & 1 ? B.Box.Max.X : B.Box.Min.X) - L.At.X)), Dy = FMath::Max(0., FMath::Abs((K & 2 ? B.Box.Max.Y : B.Box.Min.Y) - L.At.Y));
                        if (FMath::Max(Dx, Dy) < 320. && Dx + Dy < 420.) Corner[K] = FMath::Min(Corner[K], C + (Dx + Dy > 180. ? .08 : 0.));
                    }
                }
                Algo::Sort(Corner);
                Best = FMath::Min3(Corner[3], Corner[2] + .5, Corner[1] + .85);
            }
            else
                for (const FLink& L : B.Links) if (Pieces[L.To].Cost < 1.e8) Best = FMath::Min(Best, Pieces[L.To].Cost + Carry(Pieces[L.To], B, L.At));
            if (Best < B.Cost - 1.e-4) { B.Cost = Best; bMoved = true; }
        }
    }
}

bool UPalmHotelNew::StandsAt(const FVector& P, uint32 Mask) const
{
    const TArray<int32>* There = Grid.Find(FIntVector(FMath::FloorToInt32(P.X / Cell), FMath::FloorToInt32(P.Y / Cell), FMath::FloorToInt32(P.Z / Cell)));
    if (!There) return false;
    for (int32 I : *There)
    {
        const FPiece& Q = Pieces[I];
        if (Q.State != EState::Stands || !(Mask & Bit(Q.Layer)) || !Q.Box.IsInsideOrOn(P)) continue;
        for (const FPart& Part : Q.Parts)
        {
            bool bIn = Part.F.Num() > 0;
            for (const FFace& F : Part.F) if (FVector::DotProduct(F.N, P - F.P[0]) > .3) { bIn = false; break; }
            if (bIn) return true;
        }
    }
    return false;
}

static int32 CollapseAt()
{
    static const int32 At = [] { int32 N = 3; FParse::Value(FCommandLine::Get(), TEXT("-PalmHotelNewCollapse="), N); return FMath::Clamp(N, 1, 9); }();
    return At;
}

FString UPalmHotelNew::BlastAt(const FVector& Where, float Radius)
{
    if (!bBuilt) return TEXT("the new hotel is not built");
    const double Start = FPlatformTime::Seconds(), Now = Clock();
    const FVector Hit = ToWorld.InverseTransformPosition(Where);
    const double Reach = FMath::Clamp(double(Radius), 100., 900.);
    const FBox Whole(FVector(-80., -80., 0.), FVector(HouseW + 80., HouseL + 80., HouseH));
    if (Whole.ComputeSquaredDistanceToPoint(Hit) > FMath::Square(Reach * .6)) return TEXT("too far from the new hotel");
    FollowUp(true);
    Took = FTook();
    Hits.Add({ Hit, Reach, Now });
    Limit = Hits.Num() >= CollapseAt() && !OpenToCars() ? .45 : 1.;
    const FVector Inward = InwardFrom(Hit);
    int32 Cut = 0;
    for (int32 L = 0; L < Layers; ++L)
    {
        const ELayer Layer = ELayer(L);
        if (Layer == ELayer::Fit) continue;
        const double Mul = Layer == ELayer::Slab ? 1.35 : Layer == ELayer::Beam || Layer == ELayer::Column ? 1.05 : Layer == ELayer::Inner ? 1.25 : Layer == ELayer::Glass ? .8 : 1.;
        auto SizeAt = [&](const FVector& P) { const double D = FVector::Dist(P, Hit) / 620.; return Mul * (15. + 92. * FMath::Pow(FMath::Min(D, 1.4), 1.5)); };
        TArray<int32> Which, Made;
        for (int32 I = 0; I < Pieces.Num(); ++I)
        {
            const FPiece& P = Pieces[I];
            if (P.State != EState::Stands || P.Layer != Layer || P.Batch == GroundBatch) continue;
            const double D2 = P.Box.ComputeSquaredDistanceToPoint(Hit);
            if (D2 > FMath::Square(Reach * CutReach(Layer))) continue;
            if (P.bCut && P.Box.GetSize().GetMax() < 1.7 * SizeAt(P.Box.GetClosestPointTo(Hit))) continue;
            Which.Add(I);
        }
        Fracture(Which, Layer, SizeAt, 1500, Made);
        Cut += Made.Num();
    }
    const double CutMs = (FPlatformTime::Seconds() - Start) * 1000.;
    NextStep = 1;
    LastStep = GFrameCounter;
    InSight.Said = 0;
    StirUntil = Now + Restless;

    Crumbs(Hit - Inward * 20., 260, 120., -Inward * 520. + FVector(0., 0., 260.), 620., 0, 3.f, 11.f);
    Crumbs(Hit - Inward * 20., 230, 150., -Inward * 430. + FVector(0., 0., 220.), 560., 1, 4.f, 12.f);
    Crumbs(Hit - Inward * 20., 200, 190., -Inward * 330. + FVector(0., 0., 160.), 480., 2, 3.f, 12.f);

    const FVector Out = ToWorld.TransformVectorNoScale(-Inward);
    Cloud.Burst(ToWorld.TransformPosition(Hit - Inward * 40.), Out * 620. + FVector(0., 0., 60.), 340.f, 80, Rng);
    Cloud.Burst(ToWorld.TransformPosition(Hit + Inward * 170.), Out * 260., 260.f, 40, Rng);
    Cloud.Burst(ToWorld.TransformPosition(Hit - Inward * 90. - FVector(0., 0., 220.)), Out * 180. - FVector(0., 0., 330.), 260.f, 45, Rng);
    for (int32 K = 0; K < 6; ++K)
        PuffsToCome.Add({ Now + .8 + .22 * K, FVector(Hit.X, Hit.Y, 20.) - Inward * Rng.FRandRange(60.f, 380.f) + FVector(Rng.VRand().GetSafeNormal2D()) * Rng.FRandRange(50.f, 380.f), Rng.FRandRange(1.2f, 2.2f), 0, 0.f });
    const FString Result = FString::Printf(TEXT("hit=%d local=(%.0f,%.0f,%.0f) cut=%d limit=%.2f %s cut_ms=%.0f (sites %.0f clip %.0f join %.0f) ms=%.0f"), Hits.Num(), Hit.X, Hit.Y, Hit.Z, Cut, Limit, *Facts(),
        CutMs, Took.Sites * 1000., Took.Clip * 1000., Took.Join * 1000., (FPlatformTime::Seconds() - Start) * 1000.);
    UE_LOG(LogTemp, Display, TEXT("PALM_HOTELNEW_BLAST at=(%.0f,%.0f,%.0f) radius=%.0f %s"), Where.X, Where.Y, Where.Z, Radius, *Result);
    return Result;
}

FVector UPalmHotelNew::InwardFrom(const FVector& Hit) const
{
    return (FVector(FMath::Clamp(Hit.X, 320., HouseW - 320.), FMath::Clamp(Hit.Y, 320., HouseL - 320.), Hit.Z) - Hit).GetSafeNormal();
}

// What the last hit breaks out of the walls it has cut: some of it flies as blocks and the rest as crumbs, and the walls get their hole.
void UPalmHotelNew::Tear()
{
    const double Start = FPlatformTime::Seconds(), Now = Clock();
    auto Lap = [Last = Start]() mutable { const double T = FPlatformTime::Seconds(), Ms = (T - Last) * 1000.; Last = T; return Ms; };
    const FVector Hit = Hits.Last().At, Inward = InwardFrom(Hit);
    const double Reach = Hits.Last().Reach, Seed = Hits.Num() * 37.7;
    Took = FTook();
    TArray<int32> Torn1;
    int32 Shards = 0;
    for (int32 I = 0; I < Pieces.Num(); ++I)
    {
        FPiece& P = Pieces[I];
        if (P.State != EState::Stands || P.Batch == GroundBatch) continue;
        const double D = .7 * FVector::Dist(P.C, Hit) + .3 * FMath::Sqrt(P.Box.ComputeSquaredDistanceToPoint(Hit));
        if (D > 1100.) continue;
        const FVector Np = P.C / 130. + FVector(Seed);
        double S = D / (Torn(P.Layer) * Reach / 620.) * (1. - .55 * Noise(Np) - .3 * Noise(P.C / 45. + FVector(Seed)));
        if (P.Layer == ELayer::Glass) S *= .75 + .7 * Rng.FRand();
        if (S < 1.)
        {
            Torn1.Add(I);
            continue;
        }
        if (P.Layer == ELayer::Plaster && P.bCut && S < 2.1 && Noise(P.C / 75. + FVector(Seed + 9.)) > .06 + .28 * (S - 1.)) { Torn1.Add(I); continue; }
        if (P.bCut && S < 1.55 && Is(P.Layer, { ELayer::Brick, ELayer::Plaster, ELayer::Ledge, ELayer::Inner }))
        {

            const double K = 1.55 - S;
            P.Shift = -Inward * (K * (P.Layer == ELayer::Plaster ? 3.5 : 8.) * Rng.FRand()) + FVector(0., 0., -K * 3. * Rng.FRand());
            P.Turn = FRotator((Rng.FRand() - .5) * 6. * K, (Rng.FRand() - .5) * 5. * K, (Rng.FRand() - .5) * 6. * K);
            Batches[P.Batch].bDirty = true;
        }
    }
    const FVector Blow = Hit + Inward * 150.;

    for (FFallGroup& G : Falls) if (G.Pieces.Num() && FVector::Dist(Pieces[G.Pieces[0]].C, Hit) < Reach) { G.At = Now; G.bHinge = false; }
    for (FBody& B : Bodies)
    {
        UStaticMeshComponent* Part = B.Part.Get();
        if (!Part) continue;
        const FVector Mine = ToWorld.InverseTransformPosition(Part->Bounds.Origin);
        const double D = FVector::Dist(Mine, Hit);
        if (B.Hinge.IsValid() && D < 900.) B.HingeUntil = FMath::Min(B.HingeUntil, Now + .5 * Rng.FRand());
        const bool bThrown = D < Reach;
        if (!bThrown && (Mine.Z < 90. || D > 1500.)) continue;
        if (!B.bLive) Wake(int32(&B - Bodies.GetData()), Now);
        if (bThrown) Part->SetPhysicsLinearVelocity(ToWorld.TransformVectorNoScale((Mine - Blow).GetSafeNormal() + FVector(0., 0., .3)) * (700. * (1. - D / Reach) * FMath::Clamp(60. / FMath::Max(B.Size, 20.), .3, 1.4)), true);
        B.LastV = Part->GetPhysicsLinearVelocity();
    }
    TArray<FLoose> Thrown;
    for (int32 I : Torn1)
    {
        FPiece& P = Pieces[I];
        Batches[P.Batch].bDirty = true;
        Batches[P.Batch].Pieces.RemoveSwap(I);
        if (P.Card >= 0 && Cards.IsValidIndex(P.Card) && Cards[P.Card]) Cards[P.Card]->SetVisibility(false);
        const double Size = P.Box.GetSize().GetMax(), D = FVector::Dist(P.C, Hit);
        const FVector Away = .55 * (P.C - Blow).GetSafeNormal() - .75 * Inward * Rng.FRand() + FVector(0., 0., .3 * Rng.FRand()) + .35 * FVector(Rng.VRand());
        const double Speed = (60. + 1300. * FMath::Exp(-D / 190.)) * FMath::Clamp(FMath::Pow(42. / FMath::Max(Size, 10.), .45), .45, 1.5) * (.12 + 1.6 * FMath::Square(Rng.FRand()));
        const FVector V = Away.GetSafeNormal() * Speed, W = FVector(Rng.VRand()) * Rng.FRandRange(1.f, 7.f) * FMath::Clamp(60. / Size, .3, 1.5);
        if (P.Layer == ELayer::Glass)
        {
            P.State = EState::Gone;
            Shards += 1;
            Crumbs(P.C, FMath::Clamp(int32(Size / 7.), 2, 12), Size * .4, V * .7, 160., 3, 4.f, 15.f);
            continue;
        }
        if (Size < 17.)
        {
            P.State = EState::Gone;
            Crumbs(P.C, 2, Size * .3, V, 120., GritOf(P.Layer), 7.f, 15.f);
            continue;
        }
        P.State = EState::Body;
        Thrown.Add({ { I }, P.C, V, W, .1 + .12 * Rng.FRand(), Now });
    }
    const auto Smaller = [this](const FLoose& A, const FLoose& B) { return Pieces[A.Pieces[0]].Box.GetSize().GetMax() < Pieces[B.Pieces[0]].Box.GetSize().GetMax(); };
    Thrown.Sort(Smaller);
    const int32 Ground = FMath::Max(0, Thrown.Num() - MostThrown);
    double Finest = 17.;
    for (int32 K = 0; K < Ground; ++K)
    {
        FPiece& P = Pieces[Thrown[K].Pieces[0]];
        P.State = EState::Gone;
        Finest = P.Box.GetSize().GetMax();
        Crumbs(P.C, 2, Finest * .3, Thrown[K].V, 120., GritOf(P.Layer), float(.4 * Finest), float(FMath::Max(15., .75 * Finest)));
    }
    Thrown.RemoveAt(0, Ground);
    const int32 Bodied = Thrown.Num();
    Coming.Append(MoveTemp(Thrown));
    Coming.Sort(Smaller);
    const double BodyMs = Lap();
    // All of them at once, for what has been cut went from the walls to the cubes: with only some made again it would be there twice, or not at all.
    // The house that cars drive through makes them on the spot; the other one leaves its walls whole for two or three frames more, behind the fire.
    int32 Blocks = 0;
    for (const FBatch& B : Batches) Blocks += B.bDirty ? 1 : 0;
    RebuildDirty(CVarHotelNewPace.GetValueOnGameThread() && !OpenToCars() ? FrameShare : 1.e9);
    const double BuildMs = Lap();
    TornFrame = GFrameCounter;                  // what flew out is sent off from the next frame on
    Heard.Panes(this, ToWorld.TransformPosition(Hit), Shards);
    for (UStaticMeshComponent* Card : Cards) if (Card && FVector::Dist(Card->GetRelativeLocation(), Hit) < 620.) Card->SetVisibility(false);
    UE_LOG(LogTemp, Display, TEXT("PALM_HOTELNEW_TORN pieces=%d bodies=%d coming=%d finest=%.0f panes=%d blocks=%d body_ms=%.0f build_ms=%.0f (cook %.0f make %.0f)"), Torn1.Num(), Bodied, Coming.Num(), Finest, Shards,
        Blocks, BodyMs, BuildMs, Took.Cook * 1000., Took.Make * 1000.);
}

// BlastAt only cuts the walls, and raises the dust. The rest comes one step a frame, behind that dust, so that no single frame has to wait for all
// of it, and the walls take as many frames as they need.
void UPalmHotelNew::FollowUp(bool bAll)
{
    // The hole, what falls and the walls after it wait for each other. The cracks and the bars do not.
    if (!Hung(this, bAll) && NextStep < 4) return;
    while (NextStep > 0 && (bAll || GFrameCounter > LastStep))
    {
        const double Start = FPlatformTime::Seconds();
        const int32 Step = NextStep;
        NextStep = Step < 5 ? Step + 1 : 0;
        LastStep = GFrameCounter;
        if (bAll && Step == 5) continue;            // another hit is coming, and it sets all the bars again
        switch (Step)
        {
        case 1: Tear(); break;
        case 2:
            Connect();
            Weigh();
            if (Hits.Num() == CollapseAt()) LoseCorners();
            DropTheUnheld(Clock(), Hits.Last().At);
            break;
        case 3: if (!RebuildDirty(bAll ? 1.e9 : FrameShare)) NextStep = Step; break;
        case 4: MakeCracks(Hits.Last()); break;
        default: MakeBars(); break;
        }
        UE_LOG(LogTemp, Display, TEXT("PALM_HOTELNEW_AFTER step=%s falls=%d ms=%.0f"), Step == 1 ? TEXT("tear") : Step == 2 ? TEXT("fall") : Step == 3 ? TEXT("walls") : Step == 4 ? TEXT("cracks") : TEXT("bars"), Falls.Num(), (FPlatformTime::Seconds() - Start) * 1000.);
    }
}

void UPalmHotelNew::LoseCorners()
{

    struct FCorner { FVector2D At; double Z; };
    TArray<FCorner> Lost;
    for (const FVector2D& C : { FVector2D(86., 86.), FVector2D(Wide - 86., 86.) })
        for (const FHit& H : Hits) if (FVector2D::Distance(C, FVector2D(H.At)) < 320.) { Lost.Add({ FVector2D(C.X < 1000. ? 0. : Wide, C.Y < 1000. ? 0. : Long), H.At.Z }); break; }
    if (Lost.Num() == 0) return;
    auto Inside = [&Lost](const FVector& P)
    {
        for (const FCorner& C : Lost)
        {
            const double X = FMath::Abs(P.X - C.At.X), Y = FMath::Abs(P.Y - C.At.Y), R = FMath::Pow(X * X * X + Y * Y * Y, 1. / 3.);
            if (R < 470. + 260. * Noise(P / 190. + FVector(C.At.X, 3.7, 0.)) + 70. * Noise(P / 60.) && P.Z > C.Z - 40. + 120. * Noise(P / 90.)) return true;
        }
        return false;
    };
    for (int32 L = 0; L < Layers; ++L)
    {
        const ELayer Layer = ELayer(L);
        if (Is(Layer, { ELayer::Fit, ELayer::Glass })) continue;
        TArray<int32> Which, Made;
        for (int32 I = 0; I < Pieces.Num(); ++I)
        {
            const FPiece& P = Pieces[I];
            if (P.State != EState::Stands || P.Layer != Layer || P.Box.GetSize().GetMax() < 150.) continue;
            for (const FCorner& C : Lost)
                if (P.Box.Max.Z > C.Z - 60. && P.Box.ComputeSquaredDistanceToPoint(FVector(C.At.X, C.At.Y, P.C.Z)) < FMath::Square(640.)) { Which.Add(I); break; }
        }
        const double Mean = Layer == ELayer::Slab ? 88. : Layer == ELayer::Plaster ? 58. : 66.;
        Fracture(Which, Layer, [&](const FVector& P) { return Mean * (1. + .7 * Noise(P / 170.)); }, 2200, Made);
    }
    TArray<int32> Gone;
    for (int32 I = 0; I < Pieces.Num(); ++I) if (Pieces[I].State == EState::Stands && Inside(Pieces[I].C)) { Gone.Add(I); Pieces[I].State = EState::Falls; }
    Connect();
    Weigh();
    for (int32 I : Gone) { Pieces[I].State = EState::Stands; Pieces[I].Cost = 1.e9; }
    UE_LOG(LogTemp, Display, TEXT("PALM_HOTELNEW_CORNERS lost=%d pieces=%d"), Lost.Num(), Gone.Num());
}

void UPalmHotelNew::DropTheUnheld(double Now, const FVector& Hit)
{
    TArray<int32> Lost;
    for (int32 I = 0; I < Pieces.Num(); ++I) if (Pieces[I].State == EState::Stands && Pieces[I].Cost > Limit) Lost.Add(I);
    if (Lost.Num() == 0) return;

    for (int32 L = 0; L < Layers; ++L)
    {
        const ELayer Layer = ELayer(L);
        if (Is(Layer, { ELayer::Fit, ELayer::Glass })) continue;
        TArray<int32> Which, Made;
        for (int32 I : Lost) if (Pieces[I].State == EState::Stands && Pieces[I].Layer == Layer && Pieces[I].Box.GetSize().GetMax() > 190.) Which.Add(I);
        const double Mean = Layer == ELayer::Slab ? 95. : Layer == ELayer::Plaster ? 62. : 72.;
        Fracture(Which, Layer, [&](const FVector& P) { return Mean * (1. + .7 * Noise(P / 170.)); }, 1400, Made);
        Lost.Append(Made);
    }
    Lost.RemoveAll([this](int32 I) { return Pieces[I].State != EState::Stands; });
    Connect();
    double Low = 1.e9;
    for (int32 I : Lost) Low = FMath::Min(Low, Pieces[I].C.Z);

    TArray<FVector> Centres;
    TArray<double> Radii;
    for (int32 Try = 0; Try < Lost.Num() * 3; ++Try)
    {
        const FPiece& P = Pieces[Lost[Rng.RandRange(0, Lost.Num() - 1)]];
        const double R = (Lost.Num() > 700 ? 185. : 150.) * FMath::Exp((Rng.FRand() + Rng.FRand() - 1.) * .8);
        bool bFree = true;
        for (int32 C = 0; C < Centres.Num() && bFree; ++C) { FVector D = Centres[C] - P.C; D.Z *= 1.7; bFree = D.SizeSquared() > FMath::Square(.8 * (R + Radii[C])); }
        if (bFree) { Centres.Add(P.C); Radii.Add(R); }
    }
    TArray<FFallGroup> New;
    New.SetNum(Centres.Num());
    for (int32 I : Lost)
    {
        int32 Best = 0;
        double Near = 1.e30;
        for (int32 C = 0; C < Centres.Num(); ++C) { FVector D = Centres[C] - Pieces[I].C; D.Z *= 1.7; if (D.SizeSquared() < Near) { Near = D.SizeSquared(); Best = C; } }
        New[Best].Pieces.Add(I);
        Pieces[I].State = EState::Falls;
    }

    for (int32 C = 0, Was = New.Num(); C < Was; ++C)
    {
        TSet<int32> Left(New[C].Pieces);
        New[C].Pieces.Reset();
        bool bFirst = true;
        while (Left.Num())
        {
            TArray<int32> Open = { *Left.CreateConstIterator() };
            Left.Remove(Open[0]);
            for (int32 K = 0; K < Open.Num(); ++K) for (const FLink& L : Pieces[Open[K]].Links) if (Left.Remove(L.To)) Open.Add(L.To);
            if (bFirst) New[C].Pieces = Open;
            else { New.AddDefaulted_GetRef().Pieces = Open; const FVector At = Centres[C]; Centres.Add(At); }
            bFirst = false;
        }
    }
    const bool bBig = Lost.Num() > 250;
    for (int32 C = 0; C < New.Num(); ++C)
    {
        FFallGroup& G = New[C];
        if (G.Pieces.Num() == 0) continue;

        const int32 Own = Batches.AddDefaulted();
        for (int32 I : G.Pieces) { Batches[Pieces[I].Batch].Pieces.RemoveSwap(I); Batches[Pieces[I].Batch].bDirty = true; Pieces[I].Batch = Own; Batches[Own].Pieces.Add(I); }
        bool bFrame = false;
        double HingeBest = 0.;
        FVector HingeAt = FVector::ZeroVector;
        for (int32 I : G.Pieces)
        {
            const FPiece& P = Pieces[I];
            if (!Is(P.Layer, { ELayer::Slab, ELayer::Beam, ELayer::Brick, ELayer::Column, ELayer::Inner })) continue;
            bFrame = true;
            if (!Is(P.Layer, { ELayer::Slab, ELayer::Beam })) continue;
            for (const FLink& L : P.Links) if (Pieces[L.To].State == EState::Stands && Is(Pieces[L.To].Layer, { ELayer::Slab, ELayer::Beam }) && L.Area > HingeBest) { HingeBest = L.Area; HingeAt = L.At; }
        }
        const double Up = (Centres[C].Z - Low) / 1000.;
        G.bLean = bBig;
        G.At = Now + (bBig ? .10 + .32 * Up : .12) + .4 * Rng.FRand() + FVector::Dist2D(Centres[C], Hit) / (bBig ? 4500. : 6000.);
        if (!bFrame || G.Pieces.Num() == 1)
        {
            for (int32 I : G.Pieces) { FFallGroup One; One.Pieces = { I }; One.At = G.At + .8 * Rng.FRand(); Falls.Add(One); }
            continue;
        }
        if (HingeBest > 0. && FVector::Dist(Centres[C], HingeAt) < 210. && Rng.FRand() < .6f)
        {
            FVector D = Centres[C] - HingeAt; D.Z = 0.;
            if (D.Normalize()) { G.bHinge = true; G.Hinge = HingeAt; G.HingeAxis = FVector::CrossProduct(FVector::UpVector, D); G.HingeFor = !bBig && Rng.FRand() < .22f && G.Pieces.Num() < 9 && FVector::Dist(Centres[C], HingeAt) < 90. ? 1.e9 : Rng.FRandRange(.5f, 1.7f); }
        }
        Falls.Add(G);
    }

    Heard.Fall(this, ToWorld.TransformPosition(Hit), Lost.Num(), bBig && !OpenToCars());
    UE_LOG(LogTemp, Display, TEXT("PALM_HOTELNEW_FALL pieces=%d lumps=%d falls=%d low=%.0f big=%d"), Lost.Num(), Centres.Num(), Falls.Num(), Low, bBig ? 1 : 0);
    if (bBig) PalmCity::Happened(this, EPalmEvent::Collapse, ToWorld.TransformPosition(Hit));
}

FVector UPalmHotelNew::Rough(const FVector& P, const FPart& Part, ELayer Layer) const
{
    const double A = Amp(Layer);
    if (A <= 0.) return FVector::ZeroVector;
    const FVector Q = P / 52., R = P / 17.;
    FVector D(Noise(Q + FVector(11.3, 0., 0.)), Noise(Q + FVector(0., 47.1, 0.)), Noise(Q + FVector(0., 0., 83.9)));
    D += .42 * FVector(Noise(R + FVector(5.7, 1., 0.)), Noise(R + FVector(0., 29.3, 2.)), Noise(R + FVector(3., 0., 61.1)));
    D *= 1.5 * A;

    for (const FPlane& F : Part.Own)
    {
        const FVector N(F.X, F.Y, F.Z);
        const double Deep = FMath::Max(0., F.W - FVector::DotProduct(N, P)), K = FMath::Clamp(Deep / (3. * A), 0., 1.);
        D -= N * FVector::DotProduct(N, D) * (1. - K);
    }
    return D;
}
float UPalmHotelNew::SootAt(const FVector& P, int32 Of) const
{
    double S = 0.;
    for (int32 I = 0; I < FMath::Min(Of, Hits.Num()); ++I)
    {
        const FHit& H = Hits[I];
        FVector D = P - H.At;
        D.Z -= 70.;
        D.Z *= D.Z > 0. ? .62 : 1.15;
        const double R = D.Size() / 300.;
        S += .55 * FMath::Exp(-R * R) * (1. + .9 * Noise(P / 85.));
    }
    return float(FMath::Clamp(S, 0., .62));
}

void UPalmHotelNew::Emit(FPalmHNMesh& Out, const FPiece& Piece, const FVector& Origin, float Dust, bool bPose, int32 OfHits) const
{
    const FTransform Pose = bPose && (!Piece.Shift.IsNearlyZero() || !Piece.Turn.IsNearlyZero()) ? FTransform(FQuat::Identity, -Piece.C) * FTransform(Piece.Turn, Piece.C + Piece.Shift) : FTransform::Identity;
    const bool bRough = !Out.bPlain && Piece.bCut && Amp(Piece.Layer) > 0.;
    TArray<FVector> Rest, At;
    TArray<float> Soot;
    for (const FPart& Part : Piece.Parts)
        for (const FFace& F : Part.F)
        {
            if (F.P.Num() < 3) continue;
            const float FaceDust = F.bCut ? Dust * .6f : Dust;
            if (!bRough)
            {
                for (int32 I = 1; I + 1 < F.P.Num(); ++I)
                {
                    const FVector R[3] = { F.P[0], F.P[I], F.P[I + 1] };
                    FVector P[3]; float S[3];
                    for (int32 K = 0; K < 3; ++K) { P[K] = Pose.TransformPosition(R[K]) - Origin; S[K] = SootAt(R[K], OfHits); }
                    const FVector N = Pose.TransformVectorNoScale(F.N);
                    Out.Tri(F.Slot, P, R, N, F.N, S, FaceDust);
                }
                continue;
            }

            Rest.Reset(); At.Reset(); Soot.Reset();
            const FVector C = Middle(F.P);
            double Far = 0.;
            for (int32 I = 0; I < F.P.Num(); ++I)
            {
                const FVector A = F.P[I], B = F.P[(I + 1) % F.P.Num()];
                Far = FMath::Max(Far, FVector::Dist(A, C));
                const int32 Steps = FMath::Clamp(FMath::CeilToInt32(FVector::Dist(A, B) / 15.), 1, 24);
                for (int32 K = 0; K < Steps; ++K) Rest.Add(A + (B - A) * (double(K) / Steps));
            }
            const int32 Ring = Rest.Num();
            const int32 Rings = Far > 70. ? 3 : Far > 26. ? 2 : 1;
            for (int32 G = 1; G < Rings; ++G) for (int32 I = 0; I < Ring; ++I) Rest.Add(FMath::Lerp(Rest[I], C, double(G) / Rings));
            Rest.Add(C);
            for (const FVector& R : Rest) { At.Add(R + Rough(R, Part, Piece.Layer)); Soot.Add(SootAt(R, OfHits)); }
            auto Tri = [&](int32 A, int32 B, int32 D)
            {
                const FVector R[3] = { At[A], At[B], At[D] };
                FVector P[3] = { Pose.TransformPosition(R[0]) - Origin, Pose.TransformPosition(R[1]) - Origin, Pose.TransformPosition(R[2]) - Origin };
                FVector N = F.N;
                if (F.bCut) { N = FVector::CrossProduct(R[1] - R[0], R[2] - R[0]); if (!N.Normalize()) return; }
                const float S[3] = { Soot[A], Soot[B], Soot[D] };
                Out.Tri(F.Slot, P, R, Pose.TransformVectorNoScale(N), F.N, S, FaceDust);
            };
            for (int32 G = 0; G < Rings; ++G)
                for (int32 I = 0; I < Ring; ++I)
                {
                    const int32 J = (I + 1) % Ring, A = G * Ring + I, B = G * Ring + J;
                    if (G == Rings - 1) Tri(A, B, Rest.Num() - 1);
                    else
                    {
                        const int32 Q[4] = { A, B, B + Ring, A + Ring };
                        int32 Least = 0;
                        for (int32 K = 1; K < 4; ++K) { const FVector& X = Rest[Q[K]]; const FVector& Y = Rest[Q[Least]]; if (X.X < Y.X - 1.e-4 || (X.X < Y.X + 1.e-4 && (X.Y < Y.Y - 1.e-4 || (X.Y < Y.Y + 1.e-4 && X.Z < Y.Z)))) Least = K; }
                        if (Least % 2 == 0) { Tri(Q[0], Q[1], Q[2]); Tri(Q[0], Q[2], Q[3]); }
                        else { Tri(Q[0], Q[1], Q[3]); Tri(Q[1], Q[2], Q[3]); }
                    }
                }
        }
}

TSharedPtr<FSolid> UPalmHotelNew::Shape(const FPiece& P, const FVector& Origin, double Shrink) const
{
    TSharedPtr<FSolid> Out = MakeShared<FSolid>();
    for (const FPart& Part : P.Parts)
    {
        const double Weld = FMath::Square(FMath::Min(1., .3 * Part.Box.GetExtent().GetMin()));
        bool bBox = !P.bCut && Part.F.Num() == 6;
        for (const FFace& F : Part.F) bBox = bBox && F.N.GetAbs().GetMax() > .9999;
        const FVector C = Part.Box.GetCenter() - Origin, E = Part.Box.GetExtent();
        const auto AddBox = [&](double Least, double Share)
        {
            FKBoxElem& Box = Out->Boxes.Emplace_GetRef(FMath::Max(Least, Share * E.X), FMath::Max(Least, Share * E.Y), FMath::Max(Least, Share * E.Z));
            Box.Center = C;
        };
        if (bBox) { AddBox(1., 2. * (1. - Shrink)); continue; }
        FSolid::FHull Hull;
        TArray<Chaos::FConvex::FVec3Type> Points;
        for (const FFace& F : Part.F)
        {
            TArray<int32, TInlineAllocator<16>> Way;
            for (const FVector& V : F.P)
            {
                const FVector Q = Part.C + (V - Part.C) * (1. - Shrink) - Origin;
                int32 Known = Hull.Points.IndexOfByPredicate([&](const FVector& O) { return FVector::DistSquared(O, Q) < Weld; });
                if (Known < 0) { Known = Hull.Points.Add(Q); Points.Add(Chaos::FConvex::FVec3Type(Q)); }
                Way.AddUnique(Known);
            }
            for (int32 I = 1; I + 1 < Way.Num(); ++I) Hull.Index.Append({ Way[0], Way[I], Way[I + 1] });
        }
        if (Points.Num() < 4 || E.GetMin() < .3) { AddBox(1.5, 1.6); continue; }
        Hull.Shape = Chaos::FConvexPtr(new Chaos::FConvex(Points, 0.));
        if (!Recorded() && (Hull.Shape->NumVertices() < 4 || Hull.Shape->NumPlanes() < 4)) { AddBox(1.5, 1.6); continue; }
        Hull.Box = FBox(Hull.Points);
        Out->Hulls.Add(MoveTemp(Hull));
    }
    return Out;
}

UStaticMesh* UPalmHotelNew::Finish(FPalmHNCast& In, bool bTraced)
{
    if (!In.Data) return nullptr;
#if !WITH_EDITOR
    bTraced = bTraced && IsRayTracingAllowed();
#endif
    // The steps of UStaticMesh::BuildFromMeshDescriptions, without the mesh description.
    UStaticMesh* Mesh = NewObject<UStaticMesh>(this, NAME_None, RF_Transient);
    Mesh->NeverStream = Mesh->bDoFastBuild = true;
    Mesh->bSupportRayTracing = bTraced;
    // The skin repeats every metre. The packaged game wants to be told, for it streams the pictures by that; the editor measures it by itself.
    for (uint8 S : In.Used) Mesh->GetStaticMaterials().Add_GetRef(FStaticMaterial(Slots.IsValidIndex(S) ? Slots[S].Get() : nullptr, FName(SlotNames[S]))).UVChannelData = FMeshUVChannelInfo(100.f);
#if WITH_EDITOR
    for (int32 L = 0; L < In.Data->LODResources.Num(); ++L)
        for (int32 S = 0; S < In.Data->LODResources[L].Sections.Num(); ++S) Mesh->GetSectionInfoMap().Set(L, S, FMeshSectionInfo(In.Data->LODResources[L].Sections[S].MaterialIndex));
#endif
    Mesh->SetRenderData(MoveTemp(In.Data));
    if (bTraced) Mesh->GetRenderData()->InitializeRayTracingRepresentationFromRenderingLODs();
#if WITH_EDITOR
    // Here the engine works out by itself when to change to the plain form, .75 of the picture's height, and forgets ours. No component has it yet.
    const float PlainAt = Mesh->GetRenderData()->LODResources.Num() > 1 ? Mesh->GetRenderData()->ScreenSize[1].Default : 0.f;
#endif
    Mesh->InitResources();
#if WITH_EDITOR
    if (PlainAt > 0.f) Mesh->GetRenderData()->ScreenSize[1].Default = PlainAt;
#endif
    Mesh->CalculateExtendedBounds();
    Mesh->CreateBodySetup();
    UBodySetup* Body = Mesh->GetBodySetup();
    Body->InvalidatePhysicsData();
    Body->CollisionTraceFlag = CTF_UseSimpleAsComplex;
    Body->bNeverNeedsCookedCollisionData = true;
    Body->AggGeom.BoxElems = MoveTemp(In.Boxes);
    Body->AggGeom.ConvexElems = MoveTemp(In.Hulls);
    Body->bCreatedPhysicsMeshes = true;
    return Mesh;
}
UStaticMesh* UPalmHotelNew::Finish(const FPalmHNMesh& In)
{
    FPalmHNCast Cast;
    Cast.Fill(MakeArrayView(&In, 1));
    return Finish(Cast, false);
}

UStaticMeshComponent* UPalmHotelNew::NewPart(UStaticMesh* Mesh, bool bCollide)
{
    if (!Mesh || !Holder) return nullptr;
    UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(Holder);
    Part->SetMobility(EComponentMobility::Movable);
    Part->SetStaticMesh(Mesh);
    Part->SetCanEverAffectNavigation(false);
    Part->SetGenerateOverlapEvents(false);
    if (bCollide) { Part->SetCollisionProfileName(TEXT("BlockAll")); Part->SetCollisionObjectType(ECC_WorldDynamic); } else Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Part->SetupAttachment(Holder->GetRootComponent());
    return Part;
}
void UPalmHotelNew::Rebuild(const TArray<int32>& Which)
{
    if (Which.Num() == 0) return;
    TUniquePtr<FWalls> Work = MakeUnique<FWalls>();
    FWalls* const Its = Work.Get();
    Its->House = this;
    const float PlainAt = CVarHotelNewFar.GetValueOnGameThread();
    TArray<TArray<int32>> Of;
    TArray<bool> Bumpy;
    for (int32 B : Which)
    {
        FBatch& Batch = Batches[B];
        Of.Add(Batch.Pieces);
        // Only what is torn has bumps to leave out. The plain form of a whole batch would be the same once more, and Fill would throw it away.
        Bumpy.Add(PlainAt > 0.f && Batch.Pieces.ContainsByPredicate([this](int32 I) { return Pieces[I].bCut && Amp(Pieces[I].Layer) > 0.; }));
        Batch.bDirty = false;
    }
    Its->Cast = [this, Its, PlainAt, Of = MoveTemp(Of), Bumpy = MoveTemp(Bumpy)]
    {
        const double Start = FPlatformTime::Seconds();
        // By the piece and not by the batch: one of these can be half of the front.
        struct FJob { int32 K, First, Last; };
        TArray<FJob> Jobs;
        TArray<int32> From;
        for (int32 K = 0; K < Of.Num(); ++K)
        {
            From.Add(Jobs.Num());
            for (int32 First = 0, N = Of[K].Num(); First < N; First += 16) Jobs.Add({ K, First, FMath::Min(First + 16, N) });
        }
        From.Add(Jobs.Num());
        TArray<FPalmHNMesh> Bits, Plain;
        Bits.SetNum(Jobs.Num());
        if (PlainAt > 0.f) Plain.SetNum(Jobs.Num());
        ParallelFor(Jobs.Num(), [&](int32 J)
        {
            for (int32 I = Jobs[J].First; I < Jobs[J].Last; ++I)
            {
                const FPiece& P = Pieces[Of[Jobs[J].K][I]];
                Emit(Bits[J], P, FVector::ZeroVector, 0.f, true);
                if (Bumpy[Jobs[J].K]) { Plain[J].bPlain = true; Emit(Plain[J], P, FVector::ZeroVector, 0.f, true); }
                if (!P.Solid) P.Solid = Shape(P, FVector::ZeroVector, 0.);
            }
        }, EParallelForFlags::Unbalanced);
        Its->Casts.SetNum(Of.Num());
        ParallelFor(Of.Num(), [&](int32 K)
        {
            const int32 Many = From[K + 1] - From[K];
            Its->Casts[K].Fill(MakeArrayView(Bits.GetData() + From[K], Many), Bumpy[K] ? MakeArrayView(Plain.GetData() + From[K], Many) : TArrayView<FPalmHNMesh>(), PlainAt);
            for (int32 I : Of[K]) Its->Casts[K].Collide(*Pieces[I].Solid);
        }, EParallelForFlags::Unbalanced);
        Its->Took = FPlatformTime::Seconds() - Start;
    };
    Its->Hang = [this, Its, Which]
    {
        const double Start = FPlatformTime::Seconds();
        for (int32 K = 0; K < Which.Num(); ++K)
        {
            FBatch& Batch = Batches[Which[K]];
            if (UStaticMeshComponent* Old = Batch.Part.Get()) Discard(Old);
            Batch.Part.Reset();
            UStaticMeshComponent* Part = NewPart(Finish(Its->Casts[K], true), true);
            if (!Part) continue;
            if (Which[K] != GroundBatch) Part->SetCollisionResponseToChannel(PastWalls, ECR_Ignore);
            if (OpenToCars())
            {
                if (Which[K] == GroundBatch) Part->SetCollisionObjectType(ECC_WorldStatic);
                else { Part->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore); Part->SetCollisionResponseToChannel(ECC_Vehicle, ECR_Ignore); Part->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore); }
            }
            Part->RegisterComponent();
            Batch.Part = Part;
        }
        const double Make = FPlatformTime::Seconds() - Start;
        Took.Cook += Its->Took; Took.Make += Make;
        if (Its->Since == GFrameCounter) return;
        TornFrame = LastStep = GFrameCounter;       // what flew out, and the next step, from the next frame on
        UE_LOG(LogTemp, Display, TEXT("PALM_HOTELNEW_HUNG blocks=%d frames=%d behind_ms=%.0f make_ms=%.1f"), Which.Num(), int32(GFrameCounter - Its->Since), Its->Took * 1000., Make * 1000.);
    };
    if (bAside)
    {
        Work->Task = UE::Tasks::Launch(UE_SOURCE_LOCATION, [Its] { Its->Cast(); }, UE::Tasks::ETaskPriority::BackgroundHigh);
        Walls = MoveTemp(Work);
        return;
    }
    Work->Cast();
    Work->Hang();
}

// The latest batches first: what is about to fall has got one of its own, and it must be there before the wall it came out of is made without it.
// Where there is little time the threads behind make all of them, and here is only looked whether they are ready.
bool UPalmHotelNew::RebuildDirty(double Seconds)
{
    const TGuardValue<bool> Way(bAside, Seconds < 1. && !OpenToCars() && CVarHotelNewPace.GetValueOnGameThread() != 0);
    if (!Hung(this, !bAside)) return false;
    const double Until = FPlatformTime::Seconds() + Seconds;
    TArray<int32> Which;
    int32 Load = 0;
    for (int32 B = Batches.Num() - 1; B >= 0; --B)
    {
        if (!Batches[B].bDirty) continue;
        Which.Add(B);
        Load += 6 + Batches[B].Pieces.Num();
        if (bAside || Load < 250 || Seconds > 1.) continue;
        Rebuild(Which);
        Which.Reset(); Load = 0;
        if (FPlatformTime::Seconds() > Until) return false;
    }
    Rebuild(Which);
    return !Makes(this);
}

void UPalmHotelNew::MakeCracks(const FHit& Hit)
{

    struct FSide { FVector N, U; double D; };
    const FSide Sides[4] = { { FVector(0., -1., 0.), FVector(1., 0., 0.), 4. }, { FVector(-1., 0., 0.), FVector(0., 1., 0.), 4. }, { FVector(1., 0., 0.), FVector(0., 1., 0.), HouseW + 4. }, { FVector(0., 1., 0.), FVector(1., 0., 0.), HouseL + 4. } };
    for (const FSide& S : Sides)
    {
        const double Off = S.D - FVector::DotProduct(S.N, Hit.At);
        if (FMath::Abs(Off) > 260.) continue;
        const FVector C = Hit.At + S.N * (Off + .35);
        const int32 Count = 11;
        TArray<TTuple<FVector, double, double, float>> Open;
        for (int32 K = 0; K < Count; ++K) { const double A = 2. * UE_PI * (K + .7 * Rng.FRand()) / Count; Open.Add(MakeTuple(C + (S.U * FMath::Cos(A) + FVector::UpVector * FMath::Sin(A)) * Rng.FRandRange(210.f, 330.f), A, double(Rng.FRandRange(260.f, 640.f)), Rng.FRandRange(3.2f, 6.f))); }
        for (int32 I = 0; I < Open.Num() && Open.Num() < 60; ++I)
        {
            FCrack Crack;
            Crack.N = S.N;
            FVector P = Open[I].Get<0>();
            double A = Open[I].Get<1>(), Drift = A;
            const double Len = Open[I].Get<2>();
            const float Wid = Open[I].Get<3>();
            for (double L = 0.; L < Len; )
            {
                Crack.P.Add(P); Crack.W.Add(Wid * float(FMath::Pow(1. - L / Len, .7)) + .5f);
                const double Step = Rng.FRandRange(9.f, 34.f);
                Drift += Rng.FRandRange(-.28f, .28f);
                A = Drift + Rng.FRandRange(-.75f, .75f);
                P += (S.U * FMath::Cos(A) + FVector::UpVector * FMath::Sin(A)) * Step;
                L += Step;
                if (Rng.FRand() < .13f && Len - L > 90.) Open.Add(MakeTuple(P, Drift + (Rng.FRand() < .5f ? -1. : 1.) * Rng.FRandRange(.5f, 1.1f), (Len - L) * .6, Crack.W.Last() * .7f));
            }
            Cracks.Add(MoveTemp(Crack));
        }
    }
    FPalmHNMesh Out;
    const uint32 On = Bit(ELayer::Plaster);
    for (const FCrack& K : Cracks)
        for (int32 I = 0; I + 1 < K.P.Num(); ++I)
        {
            if (!StandsAt(K.P[I] - K.N * 2., On) || !StandsAt(K.P[I + 1] - K.N * 2., On)) continue;
            const FVector D = (K.P[I + 1] - K.P[I]).GetSafeNormal(), R = FVector::CrossProduct(D, K.N) * -1.;
            const FVector A = K.P[I] - D * .6 - R * (.5 * K.W[I]), B = K.P[I + 1] + D * .6 - R * (.5 * K.W[I + 1]), C = K.P[I + 1] + D * .6 + R * (.5 * K.W[I + 1]), E = K.P[I] - D * .6 + R * (.5 * K.W[I]);
            const float S[3] = { 0.f, 0.f, 0.f };
            const bool bWay = FVector::DotProduct(FVector::CrossProduct(B - A, C - A), K.N) > 0.;
            const FVector T1[3] = { A, bWay ? B : C, bWay ? C : B }, T2[3] = { A, bWay ? C : E, bWay ? E : C };
            Out.Tri(SCrack, T1, T1, K.N, K.N, S, 0.f); Out.Tri(SCrack, T2, T2, K.N, K.N, S, 0.f);
        }
    if (CrackPart) Discard(CrackPart);
    CrackPart = NewPart(Finish(Out), false);
    if (CrackPart) { CrackPart->SetCastShadow(false); CrackPart->RegisterComponent(); }
}

void UPalmHotelNew::MakeBars()
{

    FPalmHNMesh Out;
    const uint32 Solid = Bit(ELayer::Slab) | Bit(ELayer::Beam) | Bit(ELayer::Column) | Bit(ELayer::Brick);
    int32 Count = 0;
    for (const FPiece& P : Pieces)
    {
        if (P.State != EState::Stands || !P.bCut || !Is(P.Layer, { ELayer::Slab, ELayer::Beam, ELayer::Column })) continue;
        for (const FPart& Part : P.Parts)
            for (const FFace& F : Part.F)
            {
                if (!F.bCut || Count > 1500) continue;
                const bool bPost = P.Layer == ELayer::Column;
                if (bPost ? FMath::Abs(F.N.Z) < .5 : FMath::Abs(F.N.Z) > .5) continue;
                const FVector C = Middle(F.P);
                const FVector Dir = bPost ? FVector(0., 0., F.N.Z > 0. ? 1. : -1.) : FMath::Abs(F.N.X) > FMath::Abs(F.N.Y) ? FVector(FMath::Sign(F.N.X), 0., 0.) : FVector(0., FMath::Sign(F.N.Y), 0.);
                const FVector T = bPost ? FVector(1., 0., 0.) : FVector::CrossProduct(FVector::UpVector, F.N).GetSafeNormal();
                double Lo = 1.e9, Hi = -1.e9;
                for (const FVector& V : F.P) { const double K = FVector::DotProduct(V - C, T); Lo = FMath::Min(Lo, K); Hi = FMath::Max(Hi, K); }
                const double Gap = bPost ? 13. : P.Layer == ELayer::Beam ? 9. : 19.;
                for (double K = Lo + 4.; K < Hi - 1.; K += Gap)
                    for (int32 Row = 0; Row < 2; ++Row)
                    {
                        FVector A = C + T * K + (bPost ? FVector(0., Row ? 12. : -12., 0.) : FVector(0., 0., Row ? 6. : -6.));
                        FRandomStream Own(int32(GetTypeHash(FIntVector(FMath::RoundToInt32(A.X), FMath::RoundToInt32(A.Y), FMath::RoundToInt32(A.Z)))));
                        if (Own.FRand() < (bPost ? .1f : .42f) || StandsAt(A + Dir * 14., Solid)) continue;
                        const double Len = Own.FRandRange(16.f, 60.f) + (Own.FRand() < .3f ? Own.FRandRange(20.f, 95.f) : 0.f), Thick = P.Layer == ELayer::Slab ? .9 : 1.4;
                        const FVector Side = FVector::CrossProduct(FVector::UpVector, Dir).GetSafeNormal(1.e-6, FVector(1., 0., 0.));
                        const double Sag = bPost ? 0. : Own.FRandRange(-.15f, 1.1f), Bend = Own.FRandRange(-.5f, .5f);
                        TArray<FVector> Line;
                        for (int32 G = 0; G <= 5; ++G) { const double X = G / 5.; Line.Add(A - Dir * 8. + Dir * (8. + Len) * X * (1. - .25 * Sag * X) + Side * (Bend * Len * X * X) - FVector(0., 0., Sag * Len * .7 * X * X)); }
                        for (int32 G = 0; G < 5; ++G)
                        {
                            const FVector D = (Line[G + 1] - Line[G]).GetSafeNormal();
                            FVector U, V; D.FindBestAxisVectors(U, V); V = FVector::CrossProduct(D, U);
                            for (int32 Q = 0; Q < 5; ++Q)
                            {
                                const double A0 = 2. * UE_PI * Q / 5., A1 = 2. * UE_PI * (Q + 1) / 5.;
                                const FVector N0 = U * FMath::Cos(A0) + V * FMath::Sin(A0), N1 = U * FMath::Cos(A1) + V * FMath::Sin(A1), N = (N0 + N1).GetSafeNormal();
                                const FVector T1[3] = { Line[G] + N0 * Thick, Line[G] + N1 * Thick, Line[G + 1] + N1 * Thick }, T2[3] = { Line[G] + N0 * Thick, Line[G + 1] + N1 * Thick, Line[G + 1] + N0 * Thick };
                                const float S[3] = { 0.f, 0.f, 0.f };
                                Out.Tri(SBar, T1, T1, N, N, S, .15f); Out.Tri(SBar, T2, T2, N, N, S, .15f);
                            }
                        }
                        ++Count;
                    }
            }
    }
    if (BarPart) Discard(BarPart);
    BarPart = NewPart(Finish(Out), false);
    if (BarPart) BarPart->RegisterComponent();
}

void UPalmHotelNew::PassFor(int32 Index, double Seconds)
{

    if (!Bodies.IsValidIndex(Index)) return;
    UStaticMeshComponent* Part = Bodies[Index].Part.Get();
    if (!Part) return;
    Part->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Ignore);
    Part->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Ignore);
    Bodies[Index].PassUntil = Clock() + Seconds;
}

void UPalmHotelNew::MakeBodies(const TArray<FLoose>& New, TArray<int32>* Made)
{
    if (New.Num() == 0) return;
    const double Start = FPlatformTime::Seconds(), Now = Clock();
    TArray<FPalmHNCast> Casts;
    Casts.SetNum(New.Num());
    TArray<int32> Seeds;
    for (int32 K = 0; K < New.Num(); ++K) Seeds.Add(Rng.RandHelper(MAX_int32));
    ParallelFor(New.Num(), [&](int32 K)
    {
        FRandomStream Own(Seeds[K]);
        FPalmHNMesh Out;
        for (int32 I : New[K].Pieces) { Emit(Out, Pieces[I], New[K].Rest, .22f + .3f * Own.FRand(), false); Casts[K].Collide(*Shape(Pieces[I], New[K].Rest, .07)); }
        Casts[K].Fill(MakeArrayView(&Out, 1));
    }, EParallelForFlags::Unbalanced);
    const double Cooked = FPlatformTime::Seconds(), Pull = GetWorld()->GetGravityZ();

    for (int32 K = 0; K < New.Num(); ++K)
    {
        const FLoose& L = New[K];
        FBox Box(ForceInit);
        for (int32 I : L.Pieces) { Box += Pieces[I].Box; Pieces[I].State = EState::Body; }
        UStaticMeshComponent* Part = NewPart(Finish(Casts[K], Box.GetSize().GetMax() >= SmallestTraced), true);
        if (Made) Made->Add(Part ? Bodies.Num() : -1);
        if (!Part) continue;
        // Who had to wait for a few slow frames sets out from the hole all the same: only so far on their way does nothing stand in it.
        const double Late = L.Since > 0. ? FMath::Min(Now - L.Since, L.Pass) : 0.;
        FTransform At = FTransform(FQuat::Identity, L.Rest) * L.At;
        FVector V = L.V;
        if (Late > 0.)
        {
            At.AddToTranslation(V * Late + FVector(0., 0., .5 * Pull * Late * Late));
            At.SetRotation(FQuat(L.W.GetSafeNormal(), L.W.Size() * Late) * At.GetRotation());
            V.Z += Pull * Late;
        }
        Part->SetRelativeTransform(At);
        Part->SetCollisionObjectType(ECC_PhysicsBody);
        Part->SetCollisionResponseToAllChannels(ECR_Block);
        Part->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
        Part->SetCollisionResponseToChannel(ECC_Vehicle, ECR_Ignore);
        Part->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
        if (OpenToCars()) Part->SetCollisionResponseToChannel(ECC_Vehicle, ECR_Block);
        Part->SetLinearDamping(.05f);
        Part->SetAngularDamping(.35f);
        Part->RegisterComponent();
        Part->SetSimulatePhysics(true);
        if (OpenToCars()) Part->BodyInstance.SetMaxDepenetrationVelocity(260.f);
        FBody Body;
        Body.Pieces = L.Pieces; Body.Part = Part; Body.Rest = L.Rest; Body.Born = Now; Body.Size = Box.GetSize().GetMax(); Body.Seed = Seeds[K]; Body.Hits = Hits.Num();
        const FVector Vw = ToWorld.TransformVectorNoScale(V);
        Part->SetPhysicsLinearVelocity(Vw);
        Part->SetPhysicsAngularVelocityInRadians(ToWorld.TransformVectorNoScale(L.W));
        Body.LastV = Vw;
        ++MadeBodies;
        const int32 Index = Bodies.Add(MoveTemp(Body));
        if (L.Pass > 0.) PassFor(Index, FMath::Max(L.Pass - Late, .05));
    }
    Took.Cook += Cooked - Start; Took.Make += FPlatformTime::Seconds() - Cooked;
}

// The blocks a hit has broken out, the largest first, for as long as the frame has time. The others follow in the next frames, behind the fire
// and the dust: nothing could have stopped them yet, because they pass through their neighbours at first.
void UPalmHotelNew::SendOff(double Seconds)
{
    const double Until = FPlatformTime::Seconds() + Seconds;
    for (int32 Left = MostSent; Left > 0 && Coming.Num() && FPlatformTime::Seconds() < Until; )
    {
        TArray<FLoose> Next;
        while (Coming.Num() && Next.Num() < 24) Next.Add(Coming.Pop(EAllowShrinking::No));
        Left -= Next.Num();
        MakeBodies(Next);
    }
}

void UPalmHotelNew::Split(int32 Index, TArray<FLoose>& Into)
{
    UStaticMeshComponent* Part = Bodies[Index].Part.Get();
    const TArray<int32> All = Bodies[Index].Pieces;
    if (!Part || All.Num() < 2) return;
    ++Splits;
    const bool bHung = Bodies[Index].Still > .25;
    const FTransform Now = Part->GetComponentTransform();
    const FTransform At = FTransform(FQuat::Identity, -Bodies[Index].Rest) * Now.GetRelativeTransform(ToWorld);
    const FVector V = Part->GetPhysicsLinearVelocity(), W = Part->GetPhysicsAngularVelocityInRadians();
    const FVector Mid = Now.GetLocation();
    if (UPhysicsConstraintComponent* H = Bodies[Index].Hinge.Get()) H->DestroyComponent();
    Discard(Part);
    Bodies[Index].Part.Reset(); Bodies[Index].bLive = false;

    TArray<TArray<int32>> To;
    if (All.Num() <= 6) for (int32 I : All) To.Add({ I });
    else
    {
        const int32 K = FMath::Clamp(FMath::RoundToInt32(All.Num() / Rng.FRandRange(3.f, 6.f)), 2, 9);
        TArray<FVector> Seeds;
        TArray<int32> Deck = All;
        for (int32 S = 0; S < K; ++S) { Deck.Swap(S, Rng.RandRange(S, Deck.Num() - 1)); Seeds.Add(Pieces[Deck[S]].C); }
        To.SetNum(K);
        for (int32 I : All)
        {
            int32 Best = 0; double Near = 1.e30;
            for (int32 S = 0; S < K; ++S) { const double D = FVector::DistSquared(Seeds[S], Pieces[I].C); if (D < Near) { Near = D; Best = S; } }
            To[Best].Add(I);
        }
    }
    for (const TArray<int32>& Group : To)
    {
        if (Group.Num() == 0) continue;
        FVector C = FVector::ZeroVector; double Vol = 0., Size = 0.;
        for (int32 I : Group) { C += Pieces[I].C * Pieces[I].Vol; Vol += Pieces[I].Vol; Size = FMath::Max(Size, Pieces[I].Box.GetSize().GetMax()); }
        C = Vol > 1.e-3 ? C / Vol : Pieces[Group[0]].C;
        const FVector Place = ToWorld.TransformPosition(At.TransformPosition(C));
        const FVector Vel = ToWorld.InverseTransformVectorNoScale(V + FVector::CrossProduct(W, Place - Mid) + FVector(Rng.VRand()) * Rng.FRandRange(10.f, 110.f));
        const ELayer L = Pieces[Group[0]].Layer;
        if (Group.Num() == 1 && (L == ELayer::Glass || Size < 17.))
        {
            Pieces[Group[0]].State = EState::Gone;
            Crumbs(At.TransformPosition(C), L == ELayer::Glass ? 9 : 2, Size * .3, Vel, 140., GritOf(L), 5.f, 14.f);
            continue;
        }
        Into.Add({ Group, C, Vel, ToWorld.InverseTransformVectorNoScale(W) + FVector(Rng.VRand()) * Rng.FRandRange(.2f, 1.6f), bHung ? .22 : 0., 0., At });
    }
}

bool UPalmHotelNew::Carried(const UStaticMeshComponent* Part) const
{

    const FBox Box = Part->Bounds.GetBox();
    const FVector C = Box.GetCenter(), E = Box.GetExtent();
    FCollisionObjectQueryParams What(ECC_WorldStatic);
    What.AddObjectTypesToQuery(ECC_WorldDynamic);
    What.AddObjectTypesToQuery(ECC_PhysicsBody);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmHotelNewCarried), false);
    Query.AddIgnoredComponent(Part);
    const FVector2D Looks[5] = { { 0., 0. }, { .6, .6 }, { -.6, .6 }, { .6, -.6 }, { -.6, -.6 } };
    for (const FVector2D& L : Looks)
    {
        const FVector P(C.X + L.X * E.X, C.Y + L.Y * E.Y, C.Z);
        FHitResult Hit;
        if (GetWorld()->LineTraceSingleByObjectType(Hit, P, P - FVector(0., 0., E.Z + 22.), What, Query)) return true;
    }
    return false;
}

void UPalmHotelNew::TendBodies(double Now, float Dt)
{

    if (Bodies.Num())
        for (int32 K = 0, N = FMath::Min(Bodies.Num(), Now < StirUntil ? 260 : 60); K < N; ++K)
        {
            LookAt = (LookAt + 1) % Bodies.Num();
            FBody& B = Bodies[LookAt];
            UStaticMeshComponent* Part = B.Part.Get();
            if (B.bLive || !Part || Part->Bounds.GetBox().Min.Z < ToWorld.GetLocation().Z + 60. || Carried(Part)) continue;
            Wake(LookAt, Now);
            B.LastV = FVector::ZeroVector;
            StirUntil = Now + Restless;
            PassFor(LookAt, .3);
            CrumbsWakeUntil = FMath::Max(CrumbsWakeUntil, Now + 1.5);
        }
    const FVector Fall(0., 0., (GetWorld() ? GetWorld()->GetGravityZ() : -980.f) * Dt);
    TArray<int32> ToSplit;
    int32 PuffsLeft = 2, Going = 0;
    struct { FVector At; double Size = 0., Jolt = 0.; bool bWood = false; } Loudest;
    for (int32 I = 0; I < Bodies.Num(); ++I)
    {
        FBody& B = Bodies[I];
        if (!B.bLive) continue;
        UStaticMeshComponent* Part = B.Part.Get();
        if (!Part) { B.bLive = false; continue; }
        ++Going;
        if (B.Hinge.IsValid() && Now > B.HingeUntil) { B.Hinge->BreakConstraint(); B.Hinge->DestroyComponent(); B.Hinge.Reset(); }
        const FVector V = Part->GetPhysicsLinearVelocity(), W = Part->GetPhysicsAngularVelocityInRadians();
        const double Jolt = (V - B.LastV - Fall).Size(), Age = Now - B.Born;
        B.LastV = V;
        const FVector Where = Part->Bounds.Origin, Mine = ToWorld.InverseTransformPosition(Where);
        if (Mine.Z < -500.) { Discard(Part); B.bLive = false; continue; }
        if (Age > .12 && Jolt > 210.)
        {
            const int32 L = B.Pieces.Num() ? int32(Pieces[B.Pieces[0]].Layer) : 0;
            if (B.Size * Jolt > Loudest.Size * Loudest.Jolt) Loudest = { Where, B.Size, Jolt, L == int32(ELayer::Fit) };
            if (B.Size > 60. && B.Puffs < 2 && PuffsLeft > 0 && Rng.FRand() < FMath::Clamp(B.Size / 170., .12, .9))
            {
                ++B.Puffs; --PuffsLeft;
                Puff(FVector(Mine.X, Mine.Y, FMath::Max(20., Mine.Z - B.Size * .3)), float(FMath::Clamp(B.Size / 170. * (.5 + Jolt / 1100.), .4, 1.7)), 0, .35f);
            }
            if (B.Size > 30. && Small.Num() < 9000) Crumbs(Mine, FMath::Clamp(int32(B.Size / 14.), 2, 12), B.Size * .35, ToWorld.InverseTransformVectorNoScale(V) * .4 + FVector(0., 0., 90.), 170., L == int32(ELayer::Plaster) ? 2 : L == int32(ELayer::Brick) || L == int32(ELayer::Inner) ? 1 : 0, 3.f, 10.f);
            if (B.Pieces.Num() > 1 && Jolt > 260. && B.BreakAt == 0.) B.BreakAt = Now;
        }
        if (B.Size > 80. && V.Size() > 300. && Cloud.Num() < 1100 && Rng.FRand() < .12f) Cloud.Trail(Where, V, float(FMath::Min(B.Size * 1.3, 220.)), Rng);
        if (B.PassUntil > 0. && Now > B.PassUntil)
        {
            B.PassUntil = 0.;
            Part->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
            Part->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
        }
        if (B.Pieces.Num() > 1 && !B.Hinge.IsValid() && B.Still > .25 && Age > .7 && Mine.Z > 260. && B.BreakAt == 0.) B.BreakAt = Now;
        if (B.BreakAt > 0.) { ToSplit.Add(I); continue; }
        const bool bCalm = V.Size() < 9. && W.Size() < .2;
        B.Still = bCalm ? B.Still + Dt : 0.;
        if (!B.Hinge.IsValid() && B.Still > .6 && Age > 1. && Part->Bounds.GetBox().Min.Z > ToWorld.GetLocation().Z + 60. && !Carried(Part)) { B.Still = 0.; PassFor(I, .3); Part->WakeAllRigidBodies(); continue; }
        if (!B.Hinge.IsValid() && ((B.Still > .6 && Age > 1.) || (Age > 16. && V.Size() < 60.))) { Part->SetSimulatePhysics(false); Part->SetCollisionObjectType(ECC_WorldDynamic); B.bLive = false; B.Lay = Now; }
    }
    Moving = Going;
    if (Loudest.Size > 0.) Heard.Land(this, Loudest.At, Loudest.Size, Loudest.Jolt, Loudest.bWood);
    TArray<FLoose> Broken;
    for (int32 I : ToSplit) if (Broken.Num() < PerFrame) Split(I, Broken);
    MakeBodies(Broken);
    if (ToSplit.Num()) StirUntil = Now + Restless;
}

void UPalmHotelNew::Wake(int32 Index, double Now)
{
    FBody& B = Bodies[Index];
    Unpile(B.Heap);
    B.Part->SetCollisionObjectType(ECC_PhysicsBody);
    B.Part->SetSimulatePhysics(true);
    B.bLive = true; B.Still = 0.; B.Born = Now;
}

// The engine sweeps up once a minute. Until then the buffers of all that has broken up or been drawn anew stay with the graphics card, thousands
// of them after a few hits, and each makes every frame longer: so they are given back at once.
void UPalmHotelNew::Discard(UStaticMeshComponent* Part)
{
    if (UStaticMesh* Mesh = Part->GetStaticMesh()) Dead.Emplace(Mesh, GFrameCounter);
    Part->DestroyComponent();
}

void UPalmHotelNew::Sweep()
{
    for (int32 I = Dead.Num() - 1; I >= 0; --I)
    {
        if (GFrameCounter < Dead[I].Value + 4) continue;        // the renderer lets go of a component only in the frames after
        if (UStaticMesh* Mesh = Dead[I].Key.Get()) Mesh->ReleaseResources();
        Dead.RemoveAtSwap(I);
    }
}

void UPalmHotelNew::Unpile(int32 Index)
{
    if (!Heaps.IsValidIndex(Index)) return;
    FHeap& H = Heaps[Index];
    for (int32 I : H.Bodies) { Bodies[I].Heap = -1; if (UStaticMeshComponent* Part = Bodies[I].Part.Get()) Part->SetVisibility(true); }
    H.Bodies.Reset();
    if (UStaticMeshComponent* Part = H.Part.Get()) Discard(Part);
    H.Part.Reset();
    H.bStale = false;
}

// One heap a frame, and none so large that the frame would feel it: one that has lost a block, or else a new one where most of them lie.
void UPalmHotelNew::Pile(double Now)
{
    int32 Which = Heaps.IndexOfByPredicate([](const FHeap& H) { return H.bStale; });
    if (Which < 0 && ToPile.Num() == 0)
    {
        if (Now < PileAt) return;
        PileAt = Now + .5;
        TMap<FIntVector, TArray<int32>> New;
        for (int32 I = 0; I < Bodies.Num(); ++I)
        {
            const FBody& B = Bodies[I];
            const UStaticMeshComponent* Part = B.Part.Get();
            if (B.bLive || B.Heap >= 0 || !Part || Now - B.Lay < .3) continue;
            const FVector At = Part->Bounds.Origin / 500.;
            New.FindOrAdd(FIntVector(FMath::FloorToInt32(At.X), FMath::FloorToInt32(At.Y), FMath::FloorToInt32(At.Z))).Add(I);
        }
        for (const TPair<FIntVector, TArray<int32>>& Row : New)
            for (int32 First = 0; Row.Value.Num() - First > 5; First += 120)
                ToPile.Emplace(Row.Value.GetData() + First, FMath::Min(Row.Value.Num() - First, 120));
        ToPile.Sort([](const TArray<int32>& A, const TArray<int32>& B) { return A.Num() < B.Num(); });
    }
    if (Which < 0)
    {
        if (ToPile.Num() == 0) return;
        TArray<int32> Them = ToPile.Pop(EAllowShrinking::No);
        Them.RemoveAll([this](int32 I) { return Bodies[I].bLive || Bodies[I].Heap >= 0 || !Bodies[I].Part.IsValid(); });
        if (Them.Num() < 4) return;
        Which = Heaps.IndexOfByPredicate([](const FHeap& H) { return H.Bodies.Num() == 0; });
        if (Which < 0) Which = Heaps.AddDefaulted();
        Heaps[Which].Bodies = MoveTemp(Them);
    }

    FHeap& H = Heaps[Which];
    H.bStale = false;
    H.Bodies.RemoveAll([this](int32 I) { return !Bodies[I].Part.IsValid(); });
    TArray<FPalmHNMesh> Bits, Plain;
    Bits.SetNum(H.Bodies.Num());
    const float PlainAt = CVarHotelNewFar.GetValueOnGameThread();
    if (PlainAt > 0.f) Plain.SetNum(H.Bodies.Num());
    ParallelFor(H.Bodies.Num(), [&](int32 K)
    {
        const FBody& B = Bodies[H.Bodies[K]];
        const FTransform3f At(B.Part->GetComponentTransform().GetRelativeTransform(ToWorld));
        FRandomStream Own(B.Seed);
        const auto Lay = [&At](FPalmHNMesh& Mesh)
        {
            for (TArray<FPalmHNMesh::FCorner>& L : Mesh.Of)
                for (FPalmHNMesh::FCorner& C : L) { C.P = At.TransformPosition(C.P); C.N = At.TransformVectorNoScale(C.N); C.T = At.TransformVectorNoScale(C.T); }
        };
        if (PlainAt > 0.f) Plain[K].bPlain = true;
        for (int32 I : B.Pieces)
        {
            const float Dust = .22f + .3f * Own.FRand();
            Emit(Bits[K], Pieces[I], B.Rest, Dust, false, B.Hits);
            if (PlainAt > 0.f) Emit(Plain[K], Pieces[I], B.Rest, Dust, false, B.Hits);
        }
        Lay(Bits[K]);
        if (PlainAt > 0.f) Lay(Plain[K]);
    }, EParallelForFlags::Unbalanced);
    FPalmHNCast Cast;
    Cast.Fill(Bits, Plain, PlainAt);
    if (UStaticMeshComponent* Old = H.Part.Get()) Discard(Old);
    UStaticMeshComponent* Part = NewPart(Finish(Cast, true), false);
    H.Part = Part;
    if (!Part) { H.Bodies.Reset(); return; }
    Part->RegisterComponent();
    for (int32 I : H.Bodies) if (Bodies[I].Heap < 0) { Bodies[I].Heap = Which; Bodies[I].Part->SetVisibility(false); }
}

bool UPalmHotelNew::Loaded(const UStaticMeshComponent* Part) const
{
    const FBox Box = Part->Bounds.GetBox();
    const FVector C = Box.GetCenter(), E = Box.GetExtent();
    FCollisionObjectQueryParams What(ECC_WorldDynamic);
    What.AddObjectTypesToQuery(ECC_PhysicsBody);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmHotelNewLoaded), false);
    Query.AddIgnoredComponent(Part);
    return GetWorld()->OverlapAnyTestByObjectType(FVector(C.X, C.Y, Box.Max.Z + 8.), FQuat::Identity, What, FCollisionShape::MakeBox(FVector(.7 * E.X, .7 * E.Y, 8.)), Query);
}

void UPalmHotelNew::Tidy(double Now)
{
    if (Now < TidyAt) return;
    TidyAt = Now + .5;
    const APlayerCameraManager* Lens = UGameplayStatics::GetPlayerCameraManager(this, 0);
    const APawn* Him = UGameplayStatics::GetPlayerPawn(this, 0);
    if (!Lens || !Him) return;
    TArray<int32> Can;
    int32 Lying = 0;
    for (int32 I = 0; I < Bodies.Num(); ++I)
    {
        const FBody& B = Bodies[I];
        const UStaticMeshComponent* Part = B.Part.Get();
        if (!Part || B.bLive) continue;
        ++Lying;
        const FVector At = Part->Bounds.Origin;
        const UStaticMeshComponent* Drawn = B.Heap >= 0 ? Heaps[B.Heap].Part.Get() : Part;
        // On screen, not WasRecentlyRendered: the time that one reads is also refreshed by the shadow a block throws behind the camera
        if (B.Size < LargestTidied && Now - B.Born > 20. && Drawn && Now - Drawn->GetLastRenderTimeOnScreen() > 3.
            && FMath::Min(FVector::Dist(At, Lens->GetCameraLocation()), FVector::Dist(At, Him->GetActorLocation())) > TidiedFrom) Can.Add(I);
    }
    const int32 Over = FMath::Min(Lying - CVarHotelNewMaxBodies.GetValueOnGameThread(), 40);
    if (Over <= 0 || Can.Num() == 0) return;
    Can.Sort([this](int32 A, int32 B) { return Bodies[A].Size < Bodies[B].Size; });
    int32 Taken = 0;
    for (int32 K = 0; K < Can.Num() && Taken < Over; ++K)
    {
        FBody& B = Bodies[Can[K]];
        if (Loaded(B.Part.Get())) continue;
        if (Heaps.IsValidIndex(B.Heap)) { Heaps[B.Heap].Bodies.RemoveSwap(Can[K]); Heaps[B.Heap].bStale = true; B.Heap = -1; }
        Discard(B.Part.Get());
        B.Part.Reset();
        for (int32 P : B.Pieces) Pieces[P].State = EState::Gone;
        ++Taken;
    }
    if (Taken) UE_LOG(LogTemp, Display, TEXT("PALM_HOTELNEW_TIDY house=%s taken=%d of=%d"), *HolderTag().ToString(), Taken, Lying);
}

void UPalmHotelNew::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    Sweep();
    if (!bBuilt || (Hits.Num() == 0 && !bAwake)) return;
    const double Now = Clock();
    // Paced: one heavy thing a frame. The hole first, then all that flies is sent off, and only then is worked out what else comes down, by then behind the dust.
    const bool bPaced = CVarHotelNewPace.GetValueOnGameThread() != 0, bMade = Makes(this), bSends = !bMade && Coming.Num() && GFrameCounter > TornFrame && NextStep != 1;
    double Laps[6] = {}, LapAt = FPlatformTime::Seconds();
    const auto Lap = [&](int32 I) { const double T = FPlatformTime::Seconds(); Laps[I] += (T - LapAt) * 1000.; LapAt = T; };
    if (!bPaced || !bSends) FollowUp(false);
    Lap(0);
    if (!Makes(this) && Coming.Num() && GFrameCounter > TornFrame) SendOff(FrameShare);
    Lap(1);
    bool bChanged = false;
    TArray<FFallGroup> Off;
    TArray<FLoose> Down;
    for (int32 I = 0; I < Falls.Num() && Off.Num() < PerFrame; ++I)
    {
        if (Now < Falls[I].At || (NextStep > 0 && NextStep < 4)) continue;      // not before the walls stand there without it
        FFallGroup G = MoveTemp(Falls[I]);
        Falls.RemoveAtSwap(I--);
        FVector C = FVector::ZeroVector; double Vol = 0.;
        TArray<int32> Good;
        for (int32 P : G.Pieces)
        {
            if (Pieces[P].State != EState::Falls) continue;
            Batches[Pieces[P].Batch].Pieces.RemoveSwap(P);
            Batches[Pieces[P].Batch].bDirty = true;
            bChanged = true;
            if (Pieces[P].Card >= 0 && Cards.IsValidIndex(Pieces[P].Card) && Cards[Pieces[P].Card]) Cards[Pieces[P].Card]->SetVisibility(false);
            Good.Add(P);
            C += Pieces[P].C * Pieces[P].Vol; Vol += Pieces[P].Vol;
        }
        if (Good.Num() == 0) continue;
        C = Vol > 1.e-3 ? C / Vol : Pieces[Good[0]].C;

        FVector Lean = FVector::ZeroVector;
        if (G.bLean)
        {
            Lean = FVector(C.X < .5 * HouseW ? -1. : 1., C.Y < .5 * HouseL ? -1. : 1., 0.).GetSafeNormal() * (40. + .11 * C.Z) * (.5 + Rng.FRand());
        }
        if (Good.Num() > 4 && Cloud.Num() < 1200) Cloud.Burst(ToWorld.TransformPosition(C), FVector(0., 0., -160.), FMath::Clamp(90.f + 9.f * Good.Num(), 120.f, 300.f), 7, Rng);
        Down.Add({ MoveTemp(Good), C, Lean + FVector(Rng.VRand()) * 12., FVector(Rng.VRand()) * .08 + FVector::CrossProduct(FVector::UpVector, Lean) * .0022, G.bLean ? .5 : .16 });
        Off.Add(MoveTemp(G));
    }
    TArray<int32> Made;
    MakeBodies(Down, &Made);
    for (int32 K = 0; K < Made.Num(); ++K)
    {
        const FFallGroup& G = Off[K];
        if (Made[K] < 0 || !G.bHinge) continue;
        UPhysicsConstraintComponent* H = NewObject<UPhysicsConstraintComponent>(Holder);
        H->SetupAttachment(Holder->GetRootComponent());
        H->SetRelativeLocation(G.Hinge);
        H->SetRelativeRotation(FRotationMatrix::MakeFromX(G.HingeAxis).Rotator());
        H->SetLinearXLimit(LCM_Locked, 0.f); H->SetLinearYLimit(LCM_Locked, 0.f); H->SetLinearZLimit(LCM_Locked, 0.f);
        H->SetAngularTwistLimit(ACM_Free, 0.f); H->SetAngularSwing1Limit(ACM_Limited, 8.f); H->SetAngularSwing2Limit(ACM_Limited, 8.f);
        H->SetDisableCollision(true);
        H->RegisterComponent();
        H->SetConstrainedComponents(Bodies[Made[K]].Part.Get(), NAME_None, nullptr, NAME_None);
        Bodies[Made[K]].Hinge = H;
        Bodies[Made[K]].HingeUntil = Now + G.HingeFor;
    }

    if (bChanged) { CrumbsWakeUntil = Now + 4.; StirUntil = Now + Restless; }
    if ((Now < CrumbsWakeUntil || Moving > 0) && FMath::FloorToInt32(Now * 6.) != FMath::FloorToInt32((Now - DeltaTime) * 6.))
        ParallelFor(Small.Num(), [&](int32 I)
        {
            FCrumb& C = Small[I];
            const UPrimitiveComponent* On = C.bLive ? nullptr : C.On.Get();
            if (C.bLive || (On && !On->IsSimulatingPhysics()) || C.X.Z < ToWorld.GetLocation().Z - 400.) return;
            C.bLive = true; C.bMeets = false;           // what it lay on is gone, or moves
            C.Bounces = 3; C.Left = 0.; C.From = C.X; C.V = FVector::ZeroVector;
        });
    Lap(2);
    if (!bPaced) { if (bChanged) { RebuildDirty(); if (Falls.Num() == 0) { MakeBars(); } } }
    // As much of the walls as there is time for, and the rest in the next frames: what came off them goes through them for longer than that.
    else if ((NextStep == 0 || NextStep > 3) && (bChanged || (bMade && !Makes(this)) || Batches.ContainsByPredicate([](const FBatch& B) { return B.bDirty; })) && RebuildDirty(FrameShare) && Falls.Num() == 0) MakeBars();
    Lap(3);
    TendBodies(Now, DeltaTime);
    Tidy(Now);
    Pile(Now);
    CarryHim(Now);
    Lap(4);
    TendCrumbs(DeltaTime);
    TendPuffs(Now);
    Lap(5);
    if (const double Ms = Laps[0] + Laps[1] + Laps[2] + Laps[3] + Laps[4] + Laps[5]; Ms > 10. && InSight.Said < 40)
    {
        ++InSight.Said;
        UE_LOG(LogTemp, Display, TEXT("PALM_HOTELNEW_SLOW house=%s ms=%.1f steps=%.1f send=%.1f falls=%.1f walls=%.1f bodies=%.1f crumbs=%.1f coming=%d live=%d flying=%d due=%d looked=%d paced=%d"), *HolderTag().ToString(), Ms,
            Laps[0], Laps[1], Laps[2], Laps[3], Laps[4], Laps[5], Coming.Num(), Moving, InSight.Flying, InSight.Due, InSight.Looked, bPaced ? 1 : 0);
    }
    const APlayerController* Eye = GetWorld()->GetFirstPlayerController();
    if (Eye && Eye->PlayerCameraManager) Cloud.Tick(DeltaTime, Eye->PlayerCameraManager->GetCameraLocation(), float(ToWorld.GetLocation().Z) - 30.f, FVector(22., -34., 4.));
}

void UPalmHotelNew::Crumbs(const FVector& Where, int32 Count, double Spread, const FVector& Push, double Speed, int32 Kind, float SizeLow, float SizeHigh)
{
    if (!CrumbParts.IsValidIndex(Kind) || !CrumbParts[Kind]) return;
    OldCrumbs.SetNum(CrumbParts.Num());
    FOld& Old = OldCrumbs[Kind];
    if (Old.NoneIn == GFrameCounter) return;
    TArray<FTransform> New;
    const int32 First = CrumbParts[Kind]->GetInstanceCount();
    for (int32 I = 0; I < Count; ++I)
    {
        FCrumb C;
        C.X = ToWorld.TransformPosition(Where + FVector(Rng.VRand()) * Spread * FMath::Pow(Rng.FRand(), .5f));
        C.From = C.X;
        C.Left = .1 * Rng.FRand();
        C.V = ToWorld.TransformVectorNoScale(Push * Rng.FRandRange(.3f, 1.3f) + FVector(Rng.VRand()) * Speed * Rng.FRandRange(.2f, 1.f));
        C.W = FVector(Rng.VRand()) * Rng.FRandRange(2.f, 16.f);
        C.Q = FRotator(Rng.FRandRange(0.f, 360.f), Rng.FRandRange(0.f, 360.f), Rng.FRandRange(0.f, 360.f)).Quaternion();
        const float S = SizeLow * FMath::Pow(SizeHigh / SizeLow, FMath::Square(Rng.FRand())) / 10.f;
        C.S = FVector3f(S * Rng.FRandRange(.7f, 1.3f), S * Rng.FRandRange(.7f, 1.3f), Kind == 3 ? 1.f : S * Rng.FRandRange(.5f, 1.1f));
        C.Kind = Kind; C.bLive = true;
        if (Small.Num() < MostCrumbs)
        {
            C.Slot = First + New.Num();
            New.Add(FTransform(C.Q, C.X, FVector(C.S)));
            Small.Add(C);
            continue;
        }
        int32 Looked = 0;
        do Old.At = (Old.At + 1) % Small.Num();
        while ((Small[Old.At].bLive || Small[Old.At].Kind != Kind) && ++Looked < Small.Num());
        if (Looked == Small.Num()) { Old.NoneIn = GFrameCounter; break; }
        C.Slot = Small[Old.At].Slot;
        Small[Old.At] = C;
    }
    if (New.Num()) CrumbParts[Kind]->AddInstances(New, false, true);
}
void UPalmHotelNew::TendCrumbs(float Dt)
{
    UWorld* World = GetWorld();
    if (!World || Dt <= 0.f) return;
    const FVector G(0., 0., -980.);
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmHotelNewCrumb), false);
    FCollisionObjectQueryParams What(ECC_WorldStatic);
    What.AddObjectTypesToQuery(ECC_WorldDynamic);
    const double Street = ToWorld.GetLocation().Z;
    TArray<int32> Flying, Due;
    for (int32 I = 0; I < Small.Num(); ++I)
    {
        if (!Small[I].bLive) continue;
        Flying.Add(I);
        if (!Small[I].bMeets && Small[I].Left <= 0.) Due.Add(I);
    }
    // To look is dear, with all that stands and lies about. So each looks along its way for the next quarter of a second at once, not all of them for
    // the same time, and only so many in one frame. With a crowd in front of it each looks up to twice as far, and who still has to wait stays where it is.
    const double Further = FMath::Clamp(double(Due.Num()) / MostLooks, 1., 2.);
    // One look along a torn wall asks every block of that wall, some hundreds of them, and takes a quarter of a millisecond: twelve hundred were the longest part of the slow
    // frames after a hit. Paced, the walls are asked only by those who have a standing piece on their way, as the house's own list of what is where tells for next to nothing.
    // All the others, who fly away from it, pass the whole wall over with one question. And there is a time for all of them together: first come those near the street, then
    // who has waited longest, and the rest, if they have met nothing yet, fly on for a moment without having looked.
    const bool bPaced = CVarHotelNewPace.GetValueOnGameThread() != 0;
    constexpr int32 AtOnce = 96;
    FCollisionResponseContainer Outside(ECR_Ignore);        // the same two kinds of things as in What
    Outside.SetResponse(ECC_WorldStatic, ECR_Block);
    Outside.SetResponse(ECC_WorldDynamic, ECR_Block);
    const FCollisionResponseParams Past(Outside);
    const auto Walled = [&](const FVector& From, const FVector& To)
    {
        const FVector A = ToWorld.InverseTransformPosition(From), B = ToWorld.InverseTransformPosition(To), D = B - A;
        const int32 Steps = FMath::Clamp(FMath::CeilToInt32(D.Size() / (.4 * Cell)), 1, 64);
        FIntVector Last(MAX_int32);
        for (int32 S = 0; S <= Steps; ++S)
        {
            const FVector P = (A + D * (double(S) / Steps)) / Cell;
            const FIntVector At(FMath::FloorToInt32(P.X), FMath::FloorToInt32(P.Y), FMath::FloorToInt32(P.Z));
            if (At == Last) continue;
            Last = At;
            if (const TArray<int32>* There = Grid.Find(At))
                for (int32 I : *There) if (Pieces[I].State == EState::Stands && FMath::LineBoxIntersection(Pieces[I].Box, A, B, D)) return true;
        }
        return false;
    };
    const auto Low = [&](const FCrumb& C) { return C.X.Z < Street + 250. - .1 * C.V.Z; };
    if (Due.Num() > (bPaced ? AtOnce : MostLooks))
        Due.Sort([&](int32 A, int32 B)
        {
            if (bPaced) if (const bool La = Low(Small[A]), Lb = Low(Small[B]); La != Lb) return La;
            return Small[A].Left < Small[B].Left;
        });
    if (Due.Num() > MostLooks) Due.SetNum(MostLooks, EAllowShrinking::No);
    InSight.Flying = Flying.Num(); InSight.Due = Due.Num(); InSight.Looked = 0;
    const double Until = FPlatformTime::Seconds() + LookShare;
    const auto Look = [&](int32 K)
    {
        FCrumb& C = Small[Due[K]];
        const double Ahead = (.2 + .1 * FMath::Frac(.618 * Due[K])) * Further, Half = 4. * FMath::Min3(C.S.X, C.S.Y, C.S.Z);
        const FVector End = C.X + (C.V + G * (.5 * Ahead)) * Ahead, Way = (End - C.From).GetSafeNormal();
        FHitResult Hit;
        C.Left = Ahead;
        const FVector To = End + Way * Half;
        if (bPaced && !Walled(C.From, To) ? World->LineTraceSingleByChannel(Hit, C.From, To, PastWalls, Query, Past) : World->LineTraceSingleByObjectType(Hit, C.From, To, What, Query))
        {
            C.bMeets = true;
            C.Meets = Hit.ImpactPoint + Hit.ImpactNormal * Half;
            C.Normal = Hit.ImpactNormal;
            C.On = Hit.GetComponent();
            const double Far = (C.Meets - C.X) | Way, Pace = C.V | Way, Root = Pace * Pace + 2. * (G | Way) * Far;
            const double Mean = Pace + FMath::Sqrt(FMath::Max(0., Root));
            if (Far <= 0.) C.Left = 0.;
            else if (Mean > 1.) C.Left = FMath::Min(Ahead, 2. * Far / Mean);
        }
        C.From = End;
    };
    for (int32 First = 0; First < Due.Num() && (First == 0 || FPlatformTime::Seconds() < Until); )
    {
        const int32 Many = bPaced ? FMath::Min(AtOnce, Due.Num() - First) : Due.Num();
        ParallelFor(Many, [&](int32 K) { Look(First + K); }, Many < 30 ? EParallelForFlags::ForceSingleThread : EParallelForFlags::Unbalanced);
        First += Many;
        InSight.Looked = First;
    }
    ParallelFor(Flying.Num(), [&](int32 K)
    {
        FCrumb& C = Small[Flying[K]];
        const bool bLooked = C.bMeets || C.Left > 0.;
        C.Left -= Dt;
        if (!bLooked)
        {
            // Or it would fall through the street, and through the floor it lay on or has just bounced off.
            if (!bPaced || C.Bounces > 0 || C.Left < -Unseeing || Low(C)) return;
            C.X += (C.V + G * (.5 * Dt)) * Dt;
            C.V += G * Dt;
            C.From = C.X;
        }
        else
        if (C.bMeets && C.Left <= 0.)
        {
            C.bMeets = false;
            C.X = C.From = C.Meets;
            C.Left = .04;
            const double In = FMath::Min(0., C.V | C.Normal);
            C.V = (C.V - C.Normal * In) * .55 - C.Normal * In * .22;
            C.W *= .5;
            if ((++C.Bounces > 5 && C.Normal.Z > .1) || C.Bounces > 40 || (C.Normal.Z > .3 && C.V.Size() < 60.)) C.bLive = false;
        }
        else
        {
            C.X += (C.V + G * (.5 * Dt)) * Dt;
            C.V += G * Dt;
        }
        if (C.X.Z < Street - 400.) C.bLive = false;
        const double Turn = C.W.Size() * Dt;
        if (Turn > 1.e-4) C.Q = FQuat(C.W.GetSafeNormal(), Turn) * C.Q;
    }, Flying.Num() < 100 ? EParallelForFlags::ForceSingleThread : EParallelForFlags::None);
    for (int32 I : Flying) CrumbParts[Small[I].Kind]->UpdateInstanceTransform(Small[I].Slot, FTransform(Small[I].Q, Small[I].X, FVector(Small[I].S)), true, false, true);
}
void UPalmHotelNew::Puff(const FVector& Where, float Scale, int32 Kind, float For)
{
    if (Cloud.Num() > 1000) return;
    Cloud.Landing(ToWorld.TransformPosition(Where), 130.f * Scale, Rng);
    ++PuffsMade;
}
void UPalmHotelNew::TendPuffs(double Now)
{
    for (int32 I = PuffsToCome.Num() - 1; I >= 0; --I)
        if (Now >= PuffsToCome[I].At) { const FPuff P = PuffsToCome[I]; PuffsToCome.RemoveAtSwap(I); Puff(P.Where, P.Scale, P.Kind, P.For); }
}
