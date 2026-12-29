#include "PalmWalls.h"

#include "PalmCityState.h"
#include "PalmMap.h"
#include "PalmMapBeachMM.h"
#include "PalmMapBeachTraffic.h"
#include "PalmMapBeachWk.h"
#include "PalmModel.h"
#include "PalmPaper.h"
#include "PalmWallBusy.h"
#include "PalmWallKeep.h"
#include "PalmWallPack.h"
#include "PalmWallVine.h"
#include "PalmWestEnd.h"
#include "Async/ParallelFor.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/HitResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "MaterialShared.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MeshDescription.h"
#include "PixelFormat.h"
#include "StaticMeshAttributes.h"
#include "TextureResource.h"
#include "UObject/UObjectIterator.h"
#if __has_include("PalmFrontage.h")
#include "PalmFrontage.h"
#endif
#if __has_include("PalmRoofs.h")
#include "PalmRoofs.h"
#endif

namespace
{
TAutoConsoleVariable<int32> CVarWalls(TEXT("palm.Walls"), 1, TEXT("1 = old bills, graffiti, mended plaster, rain marks and mud on the walls of the back streets. 0 = bare walls, as the map has them."));
TAutoConsoleVariable<int32> CVarWallsHow(TEXT("palm.Walls.How"), 1, TEXT("1 = they are laid on the wall and take its light and its rain. 0 = thin sheets before it, without the dirt. Read when they are put up."));
TAutoConsoleVariable<float> CVarWallsMuch(TEXT("palm.Walls.Much"), 1.f, TEXT("How many bills and graffiti there are, times this, 0 to 2. Read when they are put up."));
TAutoConsoleVariable<int32> CVarWallsCoat(TEXT("palm.Walls.Coat"), 1, TEXT("1 = a long garden wall is painted in pieces, each by another hand, peeling, with the blocks showing through; and walls are cracked. 0 = as the map has them. Read when they are put up."));
TAutoConsoleVariable<int32> CVarWallsGround(TEXT("palm.Walls.Pavement"), 1, TEXT("1 = dust, weeds, dry leaves, stains and litter on the pavement along these walls. 0 = swept clean. Read when they are put up."));
TAutoConsoleVariable<int32> CVarWallsStreets(TEXT("palm.Walls.Streets"), 1, TEXT("1 = gum, stains, leaves and, near the beach, blown sand on the other pavements as well, wherever people walk. 0 = only before the garden walls. Read when they are looked for."));
TAutoConsoleVariable<int32> CVarWallsAlley(TEXT("palm.Walls.Alley"), 1, TEXT("1 = the backs of the hotels along the alley have bills, graffiti and streaks, too. 0 = as the map has them. Read at the start."));
TAutoConsoleVariable<int32> CVarWallsShutters(TEXT("palm.Walls.Shutters"), 1, TEXT("1 = the roller shutters along the alley are painted from end to end, in their folds. 0 = grey, as the map has them. Read at the start."));
TAutoConsoleVariable<int32> CVarWallsBacks(TEXT("palm.Walls.Backs"), 1, TEXT("1 = a garden wall is painted on its other side, too, where the ground behind it reaches up to the street. 0 = only towards the road. Read when the walls are found."));
TAutoConsoleVariable<int32> CVarWallsVines(TEXT("palm.Walls.Vines"), 1, TEXT("1 = flowers grow over the garden walls and hang down into the street, and stir in the wind. 0 = nothing grows there. Read at the start."));
TAutoConsoleVariable<int32> CVarWallsMurals(TEXT("palm.Walls.Murals"), 1, TEXT("1 = the large paintings end where the paint ends, and the joints, pores, flakes and cracks of the wall go through them. 0 = the sheets they were before. Read at the start."));
TAutoConsoleVariable<int32> CVarWallsKeep(TEXT("palm.Walls.Keep"), 1, TEXT("1 = the pictures are kept in Saved/PalmArt, and the next game reads them instead of painting. 0 = painted every time. Read at the start."));

const TCHAR* const PaintPaths[] = {TEXT("/Game/PalmHeat/Ground/Materials/M_PG_DecalCNR.M_PG_DecalCNR"), TEXT("/Game/PalmHeat/World/Materials/M_Palm_Masked.M_Palm_Masked")};
const FName GardenName(TEXT("PalmEdgeWalls"));
const TCHAR* const KeptName = TEXT("Walls");
const TCHAR* const MuralName = TEXT("Walls17");     // the same with the other paintings on it: one build may be started with either
const TCHAR* const SproutName = TEXT("Vines");
const TCHAR* const LeafPath = TEXT("/Game/PalmDetail/M_PalmVine.M_PalmVine");

constexpr float Grid = 40.f;            // how far apart the rays are
constexpr float Before = 45.f;          // and how far from the wall they begin
constexpr double Reach = 30000.;        // walls farther off than that wait until he comes
constexpr double Longest = 3600.;       // of one mesh
constexpr int32 Squares = 20;           // and of a piece of pavement: so many of them to either side
constexpr double Large = FPalmWallStretch::Share;         // of wall for one large painting of either sort
constexpr double OffRoad = 3200.;       // a house that begins farther from the kerb is not looked at
constexpr float Folds = 2.6f;           // no slat of a shutter stands out farther than that from the next one

struct FPaneRow { const TCHAR* Mesh; float X, Y, Z, Yaw, Wide, High; int32 Kind; };
const FPaneRow Panes[] = {
#define PALM_FAR_WINDOW(Mesh, X, Y, Z, Yaw, Wide, High, Kind) {TEXT(Mesh), X, Y, Z, Yaw, Wide, High, Kind},
#include "PalmMapBeach_Far.inl"
    {nullptr, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0}};

// One side of a house, in the space of its mesh: the windows in one plane.
struct FSide
{
    FVector Out = FVector::ForwardVector, Right = FVector::LeftVector;
    double Off = 0., R0 = 1.e9, R1 = -1.e9;
    TArray<FPalmWallBox> Panes;         // to the right and up from the middle of the mesh
    TArray<int32> Kinds;                // 0 a window, 1 a small one, 2 of a shop, 3 a door
};
using FSides = TMap<FName, TArray<FSide>>;
FSides ReadSides()
{
    FSides All;
    for (const FPaneRow& Row : Panes)
    {
        if (!Row.Mesh) break;
        const double Yaw = FMath::DegreesToRadians(double(Row.Yaw));
        const FVector Out(FMath::Cos(Yaw), FMath::Sin(Yaw), 0.), Right(Out.Y, -Out.X, 0.), At(Row.X, Row.Y, Row.Z);
        TArray<FSide>& Its = All.FindOrAdd(FName(Row.Mesh));
        const double Off = At | Out, R = At | Right;
        FSide* Side = Its.FindByPredicate([&](const FSide& S) { return (S.Out | Out) > .999 && FMath::Abs(S.Off - Off) < 20.; });
        if (!Side)
        {
            Side = &Its.AddDefaulted_GetRef();
            Side->Out = Out; Side->Right = Right; Side->Off = Off;
        }
        Side->R0 = FMath::Min(Side->R0, R - Row.Wide * .5);
        Side->R1 = FMath::Max(Side->R1, R + Row.Wide * .5);
        Side->Panes.Add({float(R - Row.Wide * .5), Row.Z - Row.High * .5f, float(R + Row.Wide * .5), Row.Z + Row.High * .5f});
        Side->Kinds.Add(Row.Kind);
    }
    return All;
}

// A piece of the wall of an old town house, as it is seen from one side.
struct FSlab
{
    UStaticMeshComponent* Its = nullptr;
    FVector Out = FVector::ForwardVector;
    double Off = 0., R0 = 0., R1 = 0., Foot = 0., High = 0.;
    bool bLow = false;
};

/** Known by its measures: a sheet without any thickness and a storey high, or a wall as thick as a hand is long and as high as a man. */
bool IsSlab(const FBox& Box)
{
    const FVector Size = Box.GetSize();
    if (Size.Y < 45. || Size.Y > 620.) return false;
    return Size.X < 1. ? Size.Z > 400. && Size.Z < 560. && Box.Min.Z < 5. : Size.X > 20. && Size.X < 35. && Size.Z > 180. && Size.Z < 220. && FMath::Abs(Box.Min.Z) < 5.;
}

/** By its measures again: a storey high, some steps wide, and behind an even front something stands back by the thickness of a wall, which is a window or a door. */
bool HoldsWindow(const FBox& Box)
{
    const FVector Size = Box.GetSize();
    return Size.X > 10. && Size.X < 30. && Size.Y > 180. && Size.Y < 450. && Size.Z > 330. && Size.Z < 560. && Box.Max.X > -.5 && Box.Max.X < 5.;
}

/** And a low sheet: where such a piece stands higher, one of them fills the gap below. */
bool IsLow(const FBox& Box)
{
    const FVector Size = Box.GetSize();
    return Size.X < 1. && Size.Y > 45. && Size.Z > 45. && Size.Z < 220.;
}

/** Also by its measures: a piece of wall as wide as a lorry needs it and as deep as an arm is long, for it holds the box into which a shutter rolls. */
bool HoldsShutter(const FBox& Box)
{
    const FVector Size = Box.GetSize();
    return Size.X > 35. && Size.X < 60. && Size.Y > 550. && Size.Y < 950. && Size.Z > 380. && Size.Z < 560. && FMath::Abs(Box.Min.Z) < 5.;
}

/** Every eighteen metres of a street are good for one large painting of either sort, and the place says which: so none comes back before it is out of sight. The first and how many. */
FIntPoint LargeOnes(const FTransform& Wall, float Long)
{
    const FVector At = Wall.GetLocation(), Out = Wall.GetUnitAxis(EAxis::X);
    const double Along = At | -Wall.GetUnitAxis(EAxis::Y);
    const int32 First = FMath::CeilToInt32(Along / Large - .5), Line = FMath::RoundToInt32((At | Out) / 2500.) * 5 + FMath::RoundToInt32(Out.Rotation().Yaw / 90.) * 3;
    return FIntPoint(24000 + First + Line, FMath::CeilToInt32((Along + Long) / Large - .5) - First);
}

/** The two sides of a street run against each other. Counted each its own way the same painting would hang over against itself somewhere along every street, so one of them counts backwards. */
bool IsOther(const FTransform& Wall)
{
    const FVector Out = Wall.GetUnitAxis(EAxis::X);
    return FMath::Abs(Out.X) > FMath::Abs(Out.Y) ? Out.X < 0. : Out.Y < 0.;
}
int32 MuralPlace(const FTransform& Wall)
{
    const int32 First = FMath::CeilToInt32((Wall.GetLocation() | -Wall.GetUnitAxis(EAxis::Y)) / Large - .5);
    return 24000 + (IsOther(Wall) ? -1 - First : First);
}

/** Leaves out every point that lies on the line between two others, or not so far beside it. */
void Straighten(TArray<FVector2f>& Line, float Off)
{
    if (Line.Num() < 3) return;
    TArray<bool> Kept;
    Kept.SetNumZeroed(Line.Num());
    Kept[0] = Kept.Last() = true;
    TArray<FIntPoint> Open;
    Open.Add(FIntPoint(0, Line.Num() - 1));
    while (Open.Num())
    {
        const FIntPoint Part = Open.Pop();
        const FVector2f A = Line[Part.X], B = Line[Part.Y];
        float Most = Off;
        int32 At = INDEX_NONE;
        for (int32 I = Part.X + 1; I < Part.Y; ++I)
            if (const float Its = FMath::Abs(Line[I].Y - FMath::Lerp(A.Y, B.Y, (Line[I].X - A.X) / FMath::Max(.001f, B.X - A.X))); Its > Most) { Most = Its; At = I; }
        if (At == INDEX_NONE) continue;
        Kept[At] = true;
        Open.Add(FIntPoint(Part.X, At));
        Open.Add(FIntPoint(At, Part.Y));
    }
    int32 To = 0;
    for (int32 I = 0; I < Line.Num(); ++I) if (Kept[I]) Line[To++] = Line[I];
    Line.SetNum(To);
}

// A game that was packed without this shader would show nothing at all.
bool CanLieOnWalls(const UMaterialInterface* Paint)
{
    const FMaterialResource* const Its = Paint ? Paint->GetMaterialResource(GMaxRHIShaderPlatform) : nullptr;
    const FMaterialShaderMap* const Map = Its ? Its->GetGameThreadShaderMap() : nullptr;
    const FMeshMaterialShaderMap* const Of = Map ? Map->GetMeshShaderMap(FHashedName(TEXT("FLocalVertexFactory"))) : nullptr;
    return Of && Of->HasShader(FHashedName(TEXT("FMeshDecalsPS")), 0);
}

UTexture2D* Picture(EPixelFormat Format, int32 Wide, int32 High, const TArray<TArray<uint8>>& Copies, bool bColour)
{
    UTexture2D* const Made = Copies.Num() ? UTexture2D::CreateTransient(Wide, High, Format) : nullptr;
    if (!Made || !Made->GetPlatformData() || Made->GetPlatformData()->Mips.Num() < 1) return nullptr;
    Made->SRGB = bColour;
    Made->NeverStream = true;
    Made->Filter = TextureFilter::TF_Default;       // walls are looked at along rather than straight
    Made->AddressX = TextureAddress::TA_Clamp;
    Made->AddressY = TextureAddress::TA_Clamp;
    for (int32 M = 0; M < Copies.Num(); ++M)
    {
        if (M > 0) Made->GetPlatformData()->Mips.Add(new FTexture2DMipMap(FMath::Max(1, Wide >> M), FMath::Max(1, High >> M), 1));
        FTexture2DMipMap& Mip = Made->GetPlatformData()->Mips[M];
        void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
        Data = Mip.BulkData.Realloc(Copies[M].Num());
        FMemory::Memcpy(Data, Copies[M].GetData(), Copies[M].Num());
        Mip.BulkData.Unlock();
    }
    Made->UpdateResource();
    return Made;
}

TArray<uint8> Plain(const TArray<FColor>& From)
{
    TArray<uint8> Is;
    Is.SetNumUninitialized(From.Num() * sizeof(FColor));
    FMemory::Memcpy(Is.GetData(), From.GetData(), Is.Num());
    return Is;
}
// The first copy is as large as all the others together three times: in strips, on as many threads.
TArray<uint8> InStrips(const TArray<FColor>& From, int32 Wide, int32 High, bool bWays)
{
    const auto Pack = [bWays, Wide](TConstArrayView<FColor> Px, int32 Tall) { return bWays ? PalmWallPack::Ways(Px, Wide, Tall) : PalmWallPack::Colours(Px, Wide, Tall); };
    const int32 Many = High >= 1024 ? 16 : 1, Tall = High / Many;
    if (Many == 1) return Pack(From, High);
    TArray<TArray<uint8>> Strips;
    Strips.SetNum(Many);
    ParallelFor(TEXT("PalmWallPack"), Many, 1, [&](int32 I) { Strips[I] = Pack(MakeArrayView(From).Slice(I * Tall * Wide, Tall * Wide), Tall); }, EParallelForFlags::BackgroundPriority);
    TArray<uint8> Is;
    Is.Reserve(Strips[0].Num() * Many);
    for (const TArray<uint8>& Each : Strips) Is.Append(Each);
    return Is;
}

// How many copies a picture has, itself and every smaller one down to a single point.
constexpr int32 CopiesOf(int32 Long) { return Long > 1 ? 1 + CopiesOf(Long / 2) : 1; }

// What is only a veil: a sheet that is cut out hard cannot show it.
bool IsVeil(const FPalmWallFace& F)
{
    const FVector2f Mid = F.Uv[0] + F.Uv[1] + F.Uv[2], At(Mid.X * PalmWallArt::Side / 3.f, Mid.Y * PalmWallArt::Tall / 3.f);
    for (const EPalmWall Kind : {EPalmWall::Drip, EPalmWall::Foot, EPalmWall::Bleach, EPalmWall::Grime, EPalmWall::Shade, EPalmWall::Coat, EPalmWall::Crack, EPalmWall::Dust, EPalmWall::Litter})
        for (int32 I = 0; I < PalmWallArt::Num(Kind); ++I)
            if (const FIntRect Cell = PalmWallArt::At(Kind, I); At.X >= Cell.Min.X && At.X <= Cell.Max.X && At.Y >= Cell.Min.Y && At.Y <= Cell.Max.Y) return true;
    return false;
}

/** From the plan of a wall into the measure of a mesh. bApart: each sheet a little farther out than those below it; otherwise the later one is drawn over the earlier. */
void Cast(FPalmModel& To, const TArray<FPalmWallFace>& From, float Off, int32 Slot, bool bApart)
{
    struct FLaid { FPalmWallBox Box; int32 Layer; };
    TArray<FLaid> Laid;
    int32 Layer = 0;
    bool bSkip = false;
    for (int32 I = 0; I < From.Num(); ++I)
    {
        const FPalmWallFace& F = From[I];
        if (bApart && I % 2 == 0)
        {
            // Two triangles are one piece.
            bSkip = IsVeil(F);
            Layer = 0;
            FPalmWallBox Box{F.P[0].X, F.P[0].Y, F.P[0].X, F.P[0].Y};
            for (int32 K = 0; K < 6 && I + K / 3 < From.Num(); ++K)
            {
                const FVector3f& P = From[I + K / 3].P[K % 3];
                Box = {FMath::Min(Box.R0, P.X), FMath::Min(Box.U0, P.Y), FMath::Max(Box.R1, P.X), FMath::Max(Box.U1, P.Y)};
            }
            if (!bSkip)
            {
                for (const FLaid& Each : Laid) if (Each.Box.Meets(Box, -.5f)) Layer = FMath::Max(Layer, Each.Layer + 1);
                Laid.Add({Box, Layer});
            }
        }
        if (bSkip) continue;
        FPalmFace& Is = To.Faces.AddDefaulted_GetRef();
        for (int32 K = 0; K < 3; ++K)
        {
            const int32 Of = K ? 3 - K : 0;     // the other way round, as the mesh wants them
            Is.P[K] = FVector3f(Off + Layer * .3f + F.P[Of].Z, -F.P[Of].X, F.P[Of].Y);
            Is.Uv[K] = F.Uv[Of];
        }
        Is.Slot = Slot;
    }
}

/** Flowers into the measure of a mesh: every corner is lit the way the mound looks there and not the way its triangle does, and tells the wind how free it is. */
FPalmCast Cast(const TArray<FPalmVine::FCorner>& From, float Off)
{
    FPalmCast Is;
    if (From.Num() < 4) return Is;
    Is.Shape = MakeShared<FMeshDescription>();
    FMeshDescription& Shape = *Is.Shape;
    FStaticMeshAttributes Parts(Shape);
    Parts.Register();
    Parts.GetVertexInstanceUVs().SetNumChannels(1);
    auto Ps = Parts.GetVertexPositions();
    auto Nor = Parts.GetVertexInstanceNormals(); auto Tan = Parts.GetVertexInstanceTangents(); auto Sign = Parts.GetVertexInstanceBinormalSigns();
    auto Uvs = Parts.GetVertexInstanceUVs(); auto Colours = Parts.GetVertexInstanceColors();
    Shape.ReserveNewVertices(From.Num());
    Shape.ReserveNewVertexInstances(From.Num());
    Shape.ReserveNewTriangles(From.Num() / 2);
    const FPolygonGroupID Group = Shape.CreatePolygonGroup();
    Parts.GetPolygonGroupMaterialSlotNames()[Group] = TEXT("S0");
    Is.Slots.Add(FPalmModel::Solid);
    const auto Turned = [](const FVector3f& P) { return FVector3f(P.Z, -P.X, P.Y); };
    for (int32 I = 0; I + 3 < From.Num(); I += 4)
    {
        const FPalmVine::FCorner* const Its = &From[I];
        const FVector3f E = Turned(Its[1].P - Its[0].P), G = Turned(Its[3].P - Its[0].P);
        const FVector2f Ue = Its[1].Uv - Its[0].Uv, Ug = Its[3].Uv - Its[0].Uv;
        const float Det = Ue.X * Ug.Y - Ug.X * Ue.Y;
        if (FMath::Abs(Det) < 1.e-9f) continue;
        const FVector3f Way = (E * Ug.Y - G * Ue.Y) / Det, Down = (G * Ue.X - E * Ug.X) / Det;
        FVertexInstanceID V[4];
        for (int32 K = 0; K < 4; ++K)
        {
            const FVertexID Point = Shape.CreateVertex();
            Ps[Point] = Turned(Its[K].P) + FVector3f(Off, 0.f, 0.f);
            V[K] = Shape.CreateVertexInstance(Point);
            const FVector3f N = Turned(Its[K].N).GetSafeNormal();
            FVector3f T = (Way - N * FVector3f::DotProduct(Way, N)).GetSafeNormal();
            if (T.IsNearlyZero()) T = E.GetSafeNormal();
            Nor[V[K]] = N;
            Tan[V[K]] = T;
            Sign[V[K]] = FVector3f::DotProduct(FVector3f::CrossProduct(N, T), Down) < 0.f ? -1.f : 1.f;
            // The mesh keeps them as a screen would have them, and that is undone here.
            const auto Part = [](float Of) { return uint8(FMath::Clamp(Of, 0.f, 1.f) * 255.f + .5f); };
            Colours[V[K]] = FVector4f(FLinearColor(FColor(Part(Its[K].Free), Part(Its[K].Light), Part(Its[K].Own), 255)));
            Uvs.Set(V[K], 0, Its[K].Uv);
        }
        // The other way round, as the mesh wants them.
        for (const FIntVector& Of : {FIntVector(0, 2, 1), FIntVector(0, 3, 2)})
        {
            const FVertexInstanceID Three[3] = {V[Of.X], V[Of.Y], V[Of.Z]};
            Shape.CreateTriangle(Group, TArrayView<const FVertexInstanceID>(Three, 3));
        }
        Is.Tris += 2;
    }
    if (Is.Tris == 0) Is.Shape.Reset();
    return Is;
}

/** From the eye to the nearest place on a wall, seen from above, squared. */
double Away(const FTransform& At, double Long, const FVector& Eye)
{
    const FVector Its = At.InverseTransformPosition(Eye);
    return FMath::Square(Its.X) + FMath::Square(FMath::Max(0., FMath::Max(Its.Y, -Its.Y - Long)));
}

/** Heights of a pavement: what differs from those round it is the top of something that stands there, and the ground goes on below. */
void Settle(TArray<FVector2f>& Ground)
{
    TArray<FVector2f> Is = Ground;
    TArray<float, TInlineAllocator<16>> Near;
    for (int32 I = 0; I < Ground.Num(); ++I)
    {
        Near.Reset();
        for (int32 K = FMath::Max(0, I - 5); K <= FMath::Min(Ground.Num() - 1, I + 5); ++K) if (Ground[K].X > FPalmWallStretch::Nowhere) Near.Add(Ground[K].X);
        Near.Sort();
        if (Near.Num() < 3 || FMath::Abs(Ground[I].X - Near[Near.Num() / 2]) > 8.f) Is[I] = FVector2f(FPalmWallStretch::Nowhere);
    }
    Ground = Is;
    for (int32 I = 1; I + 1 < Is.Num(); ++I)
    {
        if (Is[I].X > FPalmWallStretch::Nowhere || Is[I - 1].X <= FPalmWallStretch::Nowhere) continue;
        int32 J = I;
        while (J < Is.Num() && Is[J].X <= FPalmWallStretch::Nowhere) ++J;
        if (J < Is.Num() && J - I <= 2) for (int32 K = I; K < J; ++K) Ground[K] = FMath::Lerp(Is[I - 1], Is[J], float(K - I + 1) / (J - I + 1));
        I = J;
    }
}

bool IsSeen(const UPrimitiveComponent& Part)
{
    const AActor* const Of = Part.GetOwner();
    return Part.IsA<UMeshComponent>() && Part.IsVisible() && (!Of || !Of->IsHidden());
}

bool Stands(const TWeakObjectPtr<UPrimitiveComponent>& Part) { return Part.IsValid() && IsSeen(*Part); }

FAutoConsoleCommandWithWorld CmdWallsCheck(TEXT("palm.Walls.Check"), TEXT("Counts the bills and graffiti that lie more than two deep, touch a window or a door, reach past the end of their wall or hang in the air."),
    FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World) { if (UPalmWalls* const Walls = World ? World->GetSubsystem<UPalmWalls>() : nullptr) Walls->Check(); }));
}

struct UPalmWalls::FArt
{
    FPalmLetters Letters;
    bool bPacked = true, bKept = false, bMurals = false;
    TArray<TArray<uint8>> Colours, Ways, Smooth;        // each with its smaller copies
    double Took = 0.;

    static constexpr int32 First = CopiesOf(PalmWallArt::Tall), Second = First - 1, Third = First - 2;      // how many there are of each

    void Read()
    {
        const double From = FPlatformTime::Seconds();
        TArray<TArray<uint8>> All;
        if (!PalmWallKeep::Read(bMurals ? MuralName : KeptName, All) || All.Num() != First + Second + Third) return;
        for (int32 I = 0; I < All.Num(); ++I) (I < First ? Colours : I < First + Second ? Ways : Smooth).Add(MoveTemp(All[I]));
        bKept = true;
        Took = FPlatformTime::Seconds() - From;
    }
    void Write() const
    {
        // On a copy: the pictures go to the graphics card meanwhile.
        TArray<TArray<uint8>> All;
        for (const TArray<TArray<uint8>>* const Each : {&Colours, &Ways, &Smooth}) All.Append(*Each);
        if (All.Num() == First + Second + Third)
            UE::Tasks::Launch(UE_SOURCE_LOCATION, [All = MoveTemp(All), Name = bMurals ? MuralName : KeptName]()
                {
                    const double From = FPlatformTime::Seconds();
                    const bool bDone = PalmWallKeep::Write(Name, All);
                    UE_LOG(LogTemp, Display, TEXT("PALM_WALLS kept=%d ms=%.0f (for the next start)"), bDone ? 1 : 0, (FPlatformTime::Seconds() - From) * 1000.);
                }, UE::Tasks::ETaskPriority::BackgroundLow);
    }
};

struct UPalmWalls::FSprout
{
    TArray<TArray<uint8>> Colours, Ways;        // each with its smaller copies
    bool bPacked = true, bKept = false;
    double Took = 0.;

    static constexpr int32 First = CopiesOf(FPalmVine::Side), Second = First - 1;

    void Make(bool bKeep)
    {
        const double From = FPlatformTime::Seconds();
        TArray<TArray<uint8>> All;
        if (bKeep && PalmWallKeep::Read(SproutName, All) && All.Num() == First + Second)
        {
            for (int32 I = 0; I < All.Num(); ++I) (I < First ? Colours : Ways).Add(MoveTemp(All[I]));
            bKept = true;
            Took = FPlatformTime::Seconds() - From;
            return;
        }
        constexpr int32 Side = FPalmVine::Side;
        FPalmPicture Whole, Lean;
        Whole.Start(Side, Side);
        Lean.Start(Side / 2, Side / 2, FColor(128, 128, 255, 255));
        ParallelFor(TEXT("PalmVine"), FPalmVine::Cells, 1, [&](int32 I) { FPalmVine::Paint(Whole, Lean, I); }, EParallelForFlags::Unbalanced | EParallelForFlags::BackgroundPriority);
        TArray<TArray<FColor>> Copies = Whole.Copies();
        PalmWallPack::Bleed(Copies, Side, Side);
        FPalmVine::Keep(Copies);
        for (int32 M = 0; M < Copies.Num(); ++M) Colours.Add(bPacked ? InStrips(Copies[M], FMath::Max(1, Side >> M), FMath::Max(1, Side >> M), false) : Plain(Copies[M]));
        Copies = Lean.Copies();
        for (int32 M = 0; M < Copies.Num(); ++M) Ways.Add(bPacked ? InStrips(Copies[M], FMath::Max(1, Side >> (M + 1)), FMath::Max(1, Side >> (M + 1)), true) : Plain(Copies[M]));
        Took = FPlatformTime::Seconds() - From;
        if (!bKeep) return;
        All = Colours;
        All.Append(Ways);
        PalmWallKeep::Write(SproutName, All);
    }
};

struct UPalmWalls::FMade
{
    int32 Refits = 0;
    FPalmCast Flat, Loose, Vines;
    int32 Mounds = 0;
    TArray<FPalmWallBox> Sheets;
    FIntVector Faults = FIntVector::ZeroValue;
    int32 Bills = 0, Paints = 0, Rest = 0, Skipped = 0, Coats = 0, Cracks = 0, Dust = 0, Litter = 0;
};

void UPalmWalls::Deinitialize()
{
    Holder = nullptr;       // it goes with the world, and so do they
    Clear();
    Super::Deinitialize();
}

void UPalmWalls::Clear()
{
    if (IsValid(Holder)) Holder->Destroy();
    Holder = nullptr;
    Pictures.Reset();
    Paints.Reset();
    Softs.Reset();
    Coming.Reset();
    Foliage.Reset();
    Blooms.Reset();
    Art.Reset();            // the background keeps its own hold on it
    Work = UE::Tasks::FTask();
    Sprout.Reset();
    Sowing = UE::Tasks::FTask();
    Walls.Reset();
    bDealt = false;
    Planned.Reset();
    Garden.Reset();
    Unseen.Reset();
    Paved.Reset();
    Trodden.Reset();
    Stage = EStage::Waits;
    Now = INDEX_NONE;
    Turn = Rays = Seen = 0;
    Soaked = -1.f;
    Raised = 0;
    RushTill = SoakAt = SeekAt = GardenAt = StreetsAt = StandAt = OpenAt = HangAt = TellAt = OffAt = Took = Slowest = Seconds = 0.;
    bHidden = bHouses = bGarden = bStand = bBuilt = bKept = bGrows = false;
}

bool UPalmWalls::Start()
{
    if (Base.Num() == 0) for (const TCHAR* const Path : PaintPaths) Base.Add(LoadObject<UMaterialInterface>(nullptr, Path));
    const bool bCan = CanLieOnWalls(Base[0]);
    bOnWall = bCan && CVarWallsHow.GetValueOnGameThread() != 0;
    Holder = (bOnWall || Base[1]) ? PalmTinyHolder(*GetWorld()) : nullptr;
    if (!Holder)
    {
        UE_LOG(LogTemp, Display, TEXT("PALM_WALLS no paint decal=%d shader=%d cut=%d, the walls stay bare"), Base[0] ? 1 : 0, bCan ? 1 : 0, Base[1] ? 1 : 0);
        bFailed = true;
        return false;
    }
    Art = MakeShared<FArt, ESPMode::ThreadSafe>();
    Art->bMurals = bMurals = bOnWall && CVarWallsMurals.GetValueOnGameThread() != 0;       // sheets that stand off the wall one over the other are left as they were
    Art->bPacked = GPixelFormats[PF_DXT5].Supported && GPixelFormats[PF_BC5].Supported;
    if (Art->bPacked && CVarWallsKeep.GetValueOnGameThread()) Work = UE::Tasks::Launch(UE_SOURCE_LOCATION, [Into = Art]() { Into->Read(); }, UE::Tasks::ETaskPriority::BackgroundHigh);
    Sow();
    UE_LOG(LogTemp, Display, TEXT("PALM_WALLS start on_wall=%d shader=%d packed=%d black=%d murals=%d"), bOnWall ? 1 : 0, bCan ? 1 : 0, Art->bPacked ? 1 : 0, Black.bNow ? 1 : 0, bMurals ? 1 : 0);
    return true;
}

void UPalmWalls::Sow()
{
    if (!CVarWallsVines.GetValueOnGameThread() || !Base[1]) return;
    if (!Leaf) Leaf = LoadObject<UMaterialInterface>(nullptr, LeafPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
    if (const FMaterialResource* const Its = Leaf ? Leaf->GetMaterialResource(GMaxRHIShaderPlatform) : nullptr; !Its || !Its->GetGameThreadShaderMap()) Leaf = nullptr;
    Sprout = MakeShared<FSprout, ESPMode::ThreadSafe>();
    Sprout->bPacked = Art->bPacked;
    Sowing = UE::Tasks::Launch(UE_SOURCE_LOCATION, [Into = Sprout, bKeep = Art->bPacked && CVarWallsKeep.GetValueOnGameThread() != 0]() { Into->Make(bKeep); }, UE::Tasks::ETaskPriority::BackgroundNormal);
}

bool UPalmWalls::Sprouts()
{
    if (!Sprout) return true;
    if (!Sowing.IsCompleted()) return false;
    const bool bPacked = Sprout->bPacked;
    constexpr int32 Side = FPalmVine::Side;
    if (Foliage.Num() == 0) { Foliage.Add(Picture(bPacked ? PF_DXT5 : PF_B8G8R8A8, Side, Side, Sprout->Colours, true)); return false; }
    if (Foliage.Num() == 1) { Foliage.Add(Picture(bPacked ? PF_BC5 : PF_B8G8R8A8, Side / 2, Side / 2, Sprout->Ways, false)); return false; }
    // Without a paint of their own they are cut out like the bills that stand off: then no wind moves them, and no light comes through.
    UMaterialInstanceDynamic* const Made = Foliage[0] && Foliage[1] ? UMaterialInstanceDynamic::Create(Leaf ? Leaf.Get() : Base[1].Get(), this) : nullptr;
    if (Made)
    {
        Blooms.Add(Made);
        bGrows = Leaf != nullptr;
        Made->SetTextureParameterValue(bGrows ? TEXT("Leaves") : TEXT("Albedo"), Foliage[0]);
        Made->SetTextureParameterValue(bGrows ? TEXT("Bend") : TEXT("Normals"), Foliage[1]);
        if (!bGrows)
        {
            Made->SetVectorParameterValue(TEXT("UVScale"), FLinearColor(1.f, 1.f, 0.f, 0.f));
            Made->SetVectorParameterValue(TEXT("UVOffset"), FLinearColor(0.f, 0.f, 0.f, 0.f));
            Made->SetVectorParameterValue(TEXT("Glow"), FLinearColor::Black);
            Made->SetScalarParameterValue(TEXT("Metallic"), 0.f);
            Made->SetScalarParameterValue(TEXT("Opacity"), 1.f);
            Made->SetScalarParameterValue(TEXT("UseSurfaceMask"), 0.f);
        }
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_WALLS vines painted=%d ms=%.0f from_disk=%d own_paint=%d"), Made ? 1 : 0, Sprout->Took * 1000., Sprout->bKept ? 1 : 0, bGrows ? 1 : 0);
    Sprout.Reset();
    return true;
}

bool UPalmWalls::Draw()
{
    FPalmLetters& Letters = Art->Letters;
    Letters.Wide = 768;
    Letters.High = 112;
    for (const TCHAR* const Each : PalmWallArt::Words()) Letters.Words.Add(Each);
    PalmCity::Did(TEXT("wall words"));
    if (!FPalmPaper::Letters(*GetWorld(), PalmWallArt::Words(), FIntPoint(Letters.Wide, Letters.High), Letters.Ink))
    {
        // Without a picture there is nobody to see them, either.
        UE_LOG(LogTemp, Display, TEXT("PALM_WALLS no words, the walls stay bare"));
        Clear();
        bFailed = true;
        return false;
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_WALLS paints words=%d parts=%d black=%d"), Letters.Words.Num(), PalmWallArt::Parts(), Black.bNow ? 1 : 0);
    Work = UE::Tasks::Launch(UE_SOURCE_LOCATION, [Into = Art, bKeep = Art->bPacked && CVarWallsKeep.GetValueOnGameThread() != 0]()
    {
        const double From = FPlatformTime::Seconds();
        constexpr int32 Side = PalmWallArt::Side, Tall = PalmWallArt::Tall;
        Into->Letters.Measure();
        FPalmPicture Whole, Lean;
        Whole.Start(Side, Tall);
        Lean.Start(Side / 2, Tall / 2, FColor(128, 128, 255, 40));
        ParallelFor(TEXT("PalmWallArt"), PalmWallArt::Parts(), 1, [&](int32 I)
            {
                PalmWallArt::Paint(Whole, Into->Letters, I, Into->bMurals);
                PalmWallArt::Relief(Whole, Lean, I, Into->bMurals);
            }, EParallelForFlags::Unbalanced | EParallelForFlags::BackgroundPriority);
        TArray<TArray<FColor>> Copies = Whole.Copies();
        Whole.Px.Empty();
        PalmWallPack::Bleed(Copies, Side, Tall);
        for (int32 M = 0; M < Copies.Num(); ++M)
        {
            Into->Colours.Add(Into->bPacked ? InStrips(Copies[M], FMath::Max(1, Side >> M), FMath::Max(1, Tall >> M), false) : Plain(Copies[M]));
            Copies[M].Empty();
        }
        Copies = Lean.Copies();
        for (int32 M = 0; M < Copies.Num(); ++M)
        {
            const int32 Wide = FMath::Max(1, Side >> (M + 1)), High = FMath::Max(1, Tall >> (M + 1));
            Into->Ways.Add(Into->bPacked ? InStrips(Copies[M], Wide, High, true) : Plain(Copies[M]));
            if (M > 0) Into->Smooth.Add(Into->bPacked ? InStrips(Copies[M], Wide, High, false) : Plain(Copies[M]));
        }
        Into->Took = FPlatformTime::Seconds() - From;
        if (bKeep) Into->Write();
    }, UE::Tasks::ETaskPriority::BackgroundNormal);
    return true;
}

bool UPalmWalls::Dye()
{
    const bool bPacked = Art->bPacked;
    constexpr int32 Side = PalmWallArt::Side, Tall = PalmWallArt::Tall;
    switch (Pictures.Num())
    {
    case 0: Pictures.Add(Picture(bPacked ? PF_DXT5 : PF_B8G8R8A8, Side, Tall, Art->Colours, true)); Art->Colours.Empty(); break;
    case 1: Pictures.Add(Picture(bPacked ? PF_BC5 : PF_B8G8R8A8, Side / 2, Tall / 2, Art->Ways, false)); Art->Ways.Empty(); break;
    case 2: Pictures.Add(Picture(bPacked ? PF_DXT5 : PF_B8G8R8A8, Side / 4, Tall / 4, Art->Smooth, false)); Art->Smooth.Empty(); break;
    default:
        if (!Sprouts()) return false;
        for (int32 I = 0; I < 2; ++I)
        {
            UMaterialInstanceDynamic* const Made = Base[I] ? UMaterialInstanceDynamic::Create(Base[I], this) : nullptr;
            Paints.Add(Made);
            if (!Made) continue;
            Made->SetTextureParameterValue(TEXT("Albedo"), Pictures[0]);
            Made->SetTextureParameterValue(TEXT("Normals"), Pictures[1]);
            Made->SetVectorParameterValue(TEXT("UVScale"), FLinearColor(1.f, 1.f, 0.f, 0.f));
            Made->SetVectorParameterValue(TEXT("UVOffset"), FLinearColor(0.f, 0.f, 0.f, 0.f));
            if (I == 0)
            {
                Made->SetTextureParameterValue(TEXT("SurfaceMask"), Pictures[2]);
                Made->SetScalarParameterValue(TEXT("UseSurfaceMask"), 1.f);
                continue;
            }
            Made->SetVectorParameterValue(TEXT("Glow"), FLinearColor::Black);
            Made->SetScalarParameterValue(TEXT("Metallic"), 0.f);
            Made->SetScalarParameterValue(TEXT("Opacity"), 1.f);
            Made->SetScalarParameterValue(TEXT("UseSurfaceMask"), 0.f);
        }
        Took = Art->Took;
        bKept = Art->bKept;
        Art.Reset();
        Soak();
        // As wide as the graphics card has them, which may be told to take less.
        const auto Wide = [this](int32 I) { return Pictures[I] && Pictures[I]->GetResource() ? int32(Pictures[I]->GetResource()->GetSizeX()) : 0; };
        UE_LOG(LogTemp, Display, TEXT("PALM_WALLS painted ms=%.0f from_disk=%d sheet=%dx%d colours=%d lean=%d smooth=%d black=%d"), Took * 1000., bKept ? 1 : 0, Side, Tall, Wide(0), Wide(1), Wide(2), Black.bNow ? 1 : 0);
        return true;
    }
    PalmCity::Did(TEXT("wall picture"));
    if (!Pictures.Last()) { bFailed = true; return true; }
    return false;
}

void UPalmWalls::Soak()
{
    const FPalmCityState& City = PalmCity::Now(GetWorld());
    const float Want = FMath::RoundToFloat(FMath::Clamp(FMath::Max(City.Wet, City.Rain * .8f), 0.f, 1.f) * 6.f) / 6.f;
    if (Want == Soaked) return;
    Soaked = Want;
    // At night a wall that is darkened much can no longer be read: what tells of the rain is that it shines.
    const FLinearColor Tint = FMath::Lerp(FLinearColor(1.f, 1.f, 1.f), FLinearColor(.72f, .73f, .77f), Want);
    TArray<UMaterialInstanceDynamic*, TInlineAllocator<16>> All;
    for (const auto* const Each : {&Paints, &Softs}) for (UMaterialInstanceDynamic* const Paint : *Each) if (Paint) All.Add(Paint);
    for (UMaterialInstanceDynamic* const Paint : All)
    {
        Paint->SetVectorParameterValue(TEXT("Tint"), Tint);
        Paint->SetVectorParameterValue(TEXT("MaskMinimum"), FLinearColor(0.f, 0.f, 0.f, FMath::Lerp(.04f, .55f, Want)));
        Paint->SetVectorParameterValue(TEXT("MaskMaximum"), FLinearColor(1.f, 1.f, 1.f, FMath::Lerp(.62f, .96f, Want)));
        Paint->SetScalarParameterValue(TEXT("Roughness"), FMath::Lerp(.78f, .3f, Want));
    }
    for (UMaterialInstanceDynamic* const Bloom : Blooms)
    {
        if (!Bloom) continue;
        if (bGrows) { Bloom->SetScalarParameterValue(TEXT("Wet"), Want); continue; }
        Bloom->SetVectorParameterValue(TEXT("Tint"), Tint);
        Bloom->SetScalarParameterValue(TEXT("Roughness"), FMath::Lerp(.66f, .34f, Want));
    }
}

UPalmWalls::FWall& UPalmWalls::Add(UPrimitiveComponent& House, const FVector& Out, const FVector& At)
{
    FWall& Wall = Walls.AddDefaulted_GetRef();
    Wall.At = FTransform(FRotator(0., Out.Rotation().Yaw, 0.), At);
    Wall.House = &House;
    return Wall;
}

void UPalmWalls::Renew(FWall& Wall)
{
    for (const TWeakObjectPtr<UStaticMeshComponent>& Part : {Wall.Flat, Wall.Loose, Wall.Vines}) if (Part.IsValid()) Part->DestroyComponent();
    Wall.Parts.RemoveAll([](const TWeakObjectPtr<UPrimitiveComponent>& Part) { return !Stands(Part); });
    if (Wall.Parts.Num()) Wall.House = Wall.Parts[0];
    Planned.Remove(int32(&Wall - Walls.GetData()));      // it may wait for its flowers
    Wall.Made.Reset();
    Wall.On = Wall.As;
    Wall.At.SetLocation(Wall.Stood);
    Wall.Of = Wall.House;
    Wall.Is = Stands(Wall.House) && Wall.Tries++ < 40 ? FWall::Fresh : FWall::Bare;
    Wall.Asked = INDEX_NONE;
    Wall.Framed = 0;
    Wall.bBlind = false;
    Wall.Free = Wall.Shut = Wall.Air = 0;
    Wall.Cells.Empty();
    Wall.Taken.Empty();
    Wall.Holes.Empty();
    Wall.Sheets.Empty();
}

void UPalmWalls::Watch(double Time)
{
    if (Time < StandAt) return;
    StandAt = Time + .5;
    // What was hidden may have been shown since, and stops a look again; and garden walls that have been built anew are looked for anew.
    Unseen.RemoveAll([](const TWeakObjectPtr<UPrimitiveComponent>& Each) { const UPrimitiveComponent* const Its = Each.Get(); return !Its || IsSeen(*Its); });
    if (bGarden && !Garden.IsValid()) bGarden = false;
    bool bThere = true;
    uint32 Count = Raised;
#if __has_include("PalmFrontage.h")
    const UPalmFrontage* const Fronts = GetWorld()->GetSubsystem<UPalmFrontage>();
    bThere &= !Fronts || Fronts->IsSettled();
#endif
#if __has_include("PalmRoofs.h")
    const UPalmRoofs* const Roofs = GetWorld()->GetSubsystem<UPalmRoofs>();
    Count = Roofs ? Roofs->Raised() : 0;
    bThere &= !Roofs || Count > 0;
#endif
    if (bThere && (!bBuilt || Count != Raised))
    {
        // What was asked before that is asked again.
        for (FWall& Wall : Walls) if (!Wall.bGarden && !Wall.bOpen && (Wall.Is == FWall::Hung || Wall.Is == FWall::Bare)) Renew(Wall);
        RushTill = FMath::Max(RushTill, Time + 4.);
    }
    if (bThere) Raised = Count;
    bBuilt = bThere;
    // They may be switched off, or never come.
    bStand = bThere || (OpenAt > 0. && Time - OpenAt > 12.);
}

void UPalmWalls::FindHouses()
{
    bHouses = true;
    const FSides All = ReadSides();
    if (All.Num() == 0) return;
    int32 Houses = 0;
    const bool bAlley = CVarWallsAlley.GetValueOnGameThread() != 0, bShutters = bOnWall && CVarWallsShutters.GetValueOnGameThread() != 0;
    TArray<UStaticMeshComponent*> Pieces, Framed, Holders;
    for (TObjectIterator<UStaticMeshComponent> It; It; ++It)
    {
        UStaticMeshComponent* const House = *It;
        if (House->GetWorld() != GetWorld() || !House->GetStaticMesh() || House->IsA<UInstancedStaticMeshComponent>() || !House->IsRegistered()) continue;
        const TArray<FSide>* const Sides = All.Find(House->GetStaticMesh()->GetFName());
        if (!Sides && bAlley && IsSlab(House->GetStaticMesh()->GetBoundingBox()) && IsSeen(*House)) Pieces.Add(House);
        if (!Sides && bAlley && (HoldsWindow(House->GetStaticMesh()->GetBoundingBox()) || IsLow(House->GetStaticMesh()->GetBoundingBox())) && IsSeen(*House)) Framed.Add(House);
        if (!Sides && bShutters && HoldsShutter(House->GetStaticMesh()->GetBoundingBox()) && IsSeen(*House)) Holders.Add(House);
        if (!Sides || !House->IsVisible()) continue;
        ++Houses;
        const FTransform& Its = House->GetComponentTransform();
        const double Size = Its.GetScale3D().X;
        for (const FSide& Side : *Sides)
        {
            // The wall goes on past its last windows; the rays find out how far.
            const double R0 = Side.R0 - 260., Wide = (Side.R1 - Side.R0 + 520.) * Size;
            if (Side.R1 - Side.R0 < 160.) continue;
            const int32 Many = FMath::Max(1, FMath::CeilToInt32(Wide / Longest));
            const FVector Out = Its.TransformVectorNoScale(Side.Out).GetSafeNormal2D();
            for (int32 I = 0; I < Many; ++I)
            {
                const double From = R0 + Wide / Size * I / Many;
                FWall& Wall = Add(*House, Out, Its.TransformPosition(Side.Out * Side.Off + Side.Right * From));
                Wall.On.Long = float(Wide / Many);
                Wall.On.High = 300.f;
                for (int32 K = 0; K < Side.Panes.Num(); ++K)
                {
                    const FPalmWallBox& P = Side.Panes[K];
                    const bool bDoor = Side.Kinds[K] >= 2;
                    FPalmWallBox Box{float((P.R0 - From) * Size) - 4.f, bDoor ? -20.f : P.U0 * float(Size) - 4.f, float((P.R1 - From) * Size) + 4.f, P.U1 * float(Size) + 4.f};
                    if (Box.R1 < 0.f || Box.R0 > Wall.On.Long || Box.U0 > 1500.f) continue;
                    if (bDoor) { Box.R0 -= 14.f; Box.R1 += 14.f; } else Wall.On.Sills.Add(Box);
                    Wall.On.Not.Add(Box);
                }
            }
        }
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_WALLS houses=%d shapes=%d walls=%d"), Houses, All.Num(), Walls.Num());
    if (Pieces.Num()) FindAlley(Pieces, Framed);
    if (Holders.Num()) FindShutters(Holders);
}

void UPalmWalls::FindAlley(TConstArrayView<UStaticMeshComponent*> Pieces, TConstArrayView<UStaticMeshComponent*> Holders)
{
    const auto IsAlley = [](const FVector& At) { return PalmMapBeachMM::District(At) == TEXT("BACK ALLEY"); };
    TArray<FSlab> Slabs;
    for (UStaticMeshComponent* const Each : Pieces)
    {
        const FTransform& T = Each->GetComponentTransform();
        if (T.GetUnitAxis(EAxis::Z).Z < .999) continue;
        const FBox Box = Each->GetStaticMesh()->GetBoundingBox();
        for (const double Side : {1., -1.})
        {
            const double X = Side > 0. ? Box.Max.X : Box.Min.X;
            FSlab Is;
            Is.Its = Each;
            Is.bLow = Box.GetSize().X > 1.;
            Is.Out = (T.GetUnitAxis(EAxis::X) * (T.GetScale3D().X < 0. ? -Side : Side)).GetSafeNormal2D();
            const FVector Right(Is.Out.Y, -Is.Out.X, 0.), A = T.TransformPosition(FVector(X, Box.Min.Y, Box.Min.Z)), B = T.TransformPosition(FVector(X, Box.Max.Y, Box.Min.Z)), At = (A + B) * .5;
            // The middle of the alley lies before it, or a few steps aside: then it stands in a passage between two houses.
            const bool bBefore = IsAlley(At + Is.Out * 450.), bAside = !bBefore && !IsAlley(At) && (IsAlley(At + Is.Out * 150. + Right * 900.) || IsAlley(At + Is.Out * 150. - Right * 900.));
            if (!bBefore && !bAside) continue;
            Is.Off = A | Is.Out;
            Is.R0 = FMath::Min(A | Right, B | Right);
            Is.R1 = FMath::Max(A | Right, B | Right);
            Is.Foot = A.Z;
            Is.High = Box.GetSize().Z * FMath::Abs(T.GetScale3D().Z);
            Slabs.Add(Is);
        }
    }
    TArray<FSlab> Frames;
    for (UStaticMeshComponent* const Each : Holders)
    {
        const FTransform& T = Each->GetComponentTransform();
        if (T.GetUnitAxis(EAxis::Z).Z < .999) continue;
        const FBox Box = Each->GetStaticMesh()->GetBoundingBox();
        FSlab& Is = Frames.AddDefaulted_GetRef();
        Is.Its = Each;
        Is.bLow = IsLow(Box);
        Is.Out = (T.GetUnitAxis(EAxis::X) * (T.GetScale3D().X < 0. ? -1. : 1.)).GetSafeNormal2D();
        const FVector Right(Is.Out.Y, -Is.Out.X, 0.), A = T.TransformPosition(FVector(0., Box.Min.Y, Box.Min.Z)), B = T.TransformPosition(FVector(0., Box.Max.Y, Box.Min.Z));
        Is.Foot = A.Z;
        Is.Off = A | Is.Out;
        Is.R0 = FMath::Min(A | Right, B | Right);
        Is.R1 = FMath::Max(A | Right, B | Right);
    }
    // What stands in one line is one wall; between two pieces of a house there may be a window, a door or a roller shutter.
    Slabs.Sort([](const FSlab& A, const FSlab& B) { return A.R0 < B.R0; });
    TArray<bool> Used;
    Used.SetNumZeroed(Slabs.Num());
    int32 Many = 0, Low = 0, Held = 0, Slits = 0;
    double Metres = 0.;
    for (int32 I = 0; I < Slabs.Num(); ++I)
    {
        if (Used[I]) continue;
        const FSlab& First = Slabs[I];
        TArray<int32> Row;
        double End = First.R0, Solid = 0.;
        for (int32 J = I; J < Slabs.Num(); ++J)
        {
            const FSlab& Next = Slabs[J];
            if (Next.R0 - End > (First.bLow ? 12. : 950.)) break;
            if (Used[J] || Next.bLow != First.bLow || (Next.Out | First.Out) < .9998 || FMath::Abs(Next.Off - First.Off) > 2. || FMath::Abs(Next.Foot - First.Foot) > 60. || Next.R1 - First.R0 > Longest) continue;
            Used[J] = true;
            Row.Add(J);
            Solid += Next.R1 - FMath::Max(End, Next.R0);
            End = FMath::Max(End, Next.R1);
        }
        if (Solid < 150.) continue;
        FWall& Wall = Add(*First.Its, First.Out, First.Out * First.Off + FVector(First.Out.Y, -First.Out.X, 0.) * First.R0 + FVector(0., 0., First.Foot));
        Wall.bAlley = true;
        Wall.bGarden = Wall.On.bEdge = First.bLow;
        Wall.On.Long = float(End - First.R0);
        Wall.On.High = First.bLow ? float(First.High) : 330.f;
        double Reached = First.R0, Widest = 0.;
        for (const int32 J : Row)
        {
            const FSlab& Next = Slabs[J];
            const float R0 = float(Next.R0 - First.R0), R1 = float(Next.R1 - First.R0);
            Wall.Parts.Add(Next.Its);
            if (First.bLow)
            {
                Wall.Joints.Add(R0);
                Wall.Ridges.Add(Next.Foot + Next.High);
                // Between two pieces there may be a slit no wider than a hand, which the rays, forty centimetres apart, go past: nothing hangs over it.
                if (bMurals && Next.R0 - Reached > 1.) { Wall.On.Gaps.Add({float(Reached - First.R0), -60.f, R0, Wall.On.High + 60.f}); ++Slits; }
            }
            else
                for (double To = 0.; Next.R0 - Reached > 3.; Reached = To)
                {
                    const auto IsHere = [&](const FSlab& F) { return (F.Out | First.Out) > .9998 && FMath::Abs(F.Off - First.Off) < 2. && FMath::Abs(F.Foot - First.Foot) < 130.; };
                    const FSlab* const Its = Frames.FindByPredicate([&](const FSlab& F) { return !F.bLow && IsHere(F) && FMath::Abs(F.R0 - Reached) < 3. && F.R1 < Next.R0 + 3.; });
                    To = Its ? Its->R1 : Next.R0;
                    if (!Its) { Wall.On.Not.Add({float(Reached - First.R0) - 4.f, -20.f, R0 + 4.f, 470.f}); continue; }
                    Wall.Parts.Add(Its->Its);
                    for (const FSlab& F : Frames) if (F.bLow && IsHere(F) && F.R0 < To - 5. && F.R1 > Reached + 5.) Wall.Parts.Add(F.Its);
                    Wall.Panes.Add(FVector2f(float(Reached - First.R0), float(To - First.R0)));
                    ++Held;
                }
            if (Next.R1 - Next.R0 > Widest) { Widest = Next.R1 - Next.R0; Wall.Clear = (R0 + R1) * .5f; }
            Reached = FMath::Max(Reached, Next.R1);
        }
        ++(First.bLow ? Low : Many);
        Metres += Solid * .01;
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_WALLS alley pieces=%d of=%d walls=%d low=%d framed=%d of=%d metres=%.0f slits=%d"), Slabs.Num(), Pieces.Num(), Many, Low, Held, Frames.Num(), Metres, Slits);
}

void UPalmWalls::FindShutters(TConstArrayView<UStaticMeshComponent*> Pieces)
{
    const auto IsAlley = [](const FVector& At) { return PalmMapBeachMM::District(At) == TEXT("BACK ALLEY"); };
    struct FHolder { UStaticMeshComponent* Its; FVector At, Out; double Long; };
    TArray<FHolder> All;
    for (UStaticMeshComponent* const Each : Pieces)
    {
        const FTransform& T = Each->GetComponentTransform();
        if (T.GetUnitAxis(EAxis::Z).Z < .999) continue;
        const FBox Box = Each->GetStaticMesh()->GetBoundingBox();
        for (const double Side : {1., -1.})
        {
            // Some lie a yard's depth away from the alley.
            const double X = Side > 0. ? Box.Max.X : Box.Min.X;
            const FVector Out = (T.GetUnitAxis(EAxis::X) * (T.GetScale3D().X < 0. ? -Side : Side)).GetSafeNormal2D(), Right(Out.Y, -Out.X, 0.);
            const FVector A = T.TransformPosition(FVector(X, Box.Min.Y, 0.)), B = T.TransformPosition(FVector(X, Box.Max.Y, 0.)), Middle = (A + B) * .5;
            if (IsAlley(Middle + Out * 450.) || IsAlley(Middle + Out * 950.)) All.Add({Each, (A | Right) < (B | Right) ? A : B, Out, FVector::Dist2D(A, B)});
        }
    }
    All.Sort([](const FHolder& A, const FHolder& B) { return A.At.Y < B.At.Y; });
    // Nobody wants to see the same picture twice along the alley: each gets the one whose like is farthest away, on a wall or on another of them.
    struct FPicture { FVector At; EPalmWall Kind; int32 Which; };
    TArray<FPicture> Known;
    // With bMurals these choose first, and the walls keep away from them.
    if (!bMurals) for (const FWall& Wall : Walls)
    {
        if (!Wall.bAlley) continue;
        const FIntPoint Ones = LargeOnes(Wall.At, Wall.On.Long);
        for (int32 K = 0; K < Ones.Y; ++K)
            for (const EPalmWall Kind : {EPalmWall::Piece, EPalmWall::Figure})
                Known.Add({Wall.At.TransformPosition(FVector(0., -Wall.On.Long * (K + .5) / Ones.Y, 0.)), Kind, (Ones.X + K) % PalmWallArt::Num(Kind)});
    }
    const auto Pick = [&Known, this](EPalmWall Kind, const FVector& At)
    {
        int32 Best = 0;
        double Farthest = -1.;
        for (int32 I = 0; I < PalmWallArt::Num(Kind, bMurals); ++I)
        {
            double Its = 1.e9;
            for (const FPicture& Each : Known) if (Each.Kind == Kind && Each.Which == I) Its = FMath::Min(Its, FVector::Dist2D(Each.At, At));
            if (Its > Farthest) { Farthest = Its; Best = I; }
        }
        Known.Add({At, Kind, Best});
        return Best;
    };
    for (int32 I = 0; I < All.Num(); ++I)
    {
        FWall& Wall = Add(*All[I].Its, All[I].Out, All[I].At);
        Wall.bAlley = Wall.bShutter = Wall.On.bEdge = true;
        Wall.Parts.Add(All[I].Its);
        Wall.On.Long = float(All[I].Long);
        Wall.On.High = 330.f;
        // Every fourth shows a creature or two.
        const FVector Middle = Wall.At.TransformPosition(FVector(0., -All[I].Long * .5, 0.));
        const bool bCreature = I % 4 == 1;
        Wall.On.Big = Pick(bCreature ? EPalmWall::Figure : EPalmWall::Piece, Middle) + (bCreature ? PalmWallArt::Num(EPalmWall::Piece, bMurals) : 0);
        Wall.On.Bigs = bCreature && All[I].Long > 700. ? Pick(EPalmWall::Figure, Middle) : 0;
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_WALLS shutters=%d of=%d"), All.Num(), Pieces.Num());
}

void UPalmWalls::Murals()
{
    bDealt = true;
    TArray<FPalmWallTurns::FWall> All;
    TArray<int32> Of;
    const int32 Long = PalmWallArt::Num(EPalmWall::Piece, true);
    for (int32 I = 0; I < Walls.Num(); ++I)
    {
        const FWall& Wall = Walls[I];
        if (Wall.bOpen || !Stands(Wall.House)) continue;
        const FVector At = Wall.At.GetLocation(), Out = Wall.At.GetUnitAxis(EAxis::X);
        FPalmWallTurns::FWall Is;
        Is.At = FVector2f(float(At.X), float(At.Y));
        Is.Out = FVector2f(float(Out.X), float(Out.Y));
        Is.Long = Wall.On.Long;
        Is.Along = float(At | -Wall.At.GetUnitAxis(EAxis::Y));
        Is.Many = Wall.bShutter ? 1 : LargeOnes(Wall.At, Wall.On.Long).Y;
        Is.Place = MuralPlace(Wall.At);
        Is.bOther = IsOther(Wall.At);
        // Those along the road first, then the alley, then the houses; last what looks away from the road.
        Is.Rank = Wall.bBack ? 3 : Wall.bAlley ? 1 : Wall.bGarden ? 0 : 2;
        if (!Wall.bShutter) Is.Turns = Wall.On.Turns;
        else if (Wall.On.Big < Long) Is.Turns.Add(FIntPoint(Wall.On.Big, -1));
        else { Is.Turns.Add(FIntPoint(-1, Wall.On.Big - Long)); if (Wall.On.Long > 700.f) Is.Turns.Add(FIntPoint(-1, Wall.On.Bigs)); }
        All.Add(Is);
        Of.Add(I);
    }
    const FIntPoint Many = FPalmWallTurns::Deal(All);
    for (int32 K = 0; K < Of.Num(); ++K) if (FWall& Wall = Walls[Of[K]]; !Wall.bShutter) Wall.On.Turns = Wall.As.Turns = All[K].Turns;
    UE_LOG(LogTemp, Display, TEXT("PALM_WALLS murals walls=%d places=%d left_bare=%d apart_m=%.0f"), All.Num(), Many.X, Many.Y, FPalmWallTurns::Apart * .01f);
}

bool UPalmWalls::FindGarden()
{
    UInstancedStaticMeshComponent* Its = nullptr;
    for (TObjectIterator<UInstancedStaticMeshComponent> It; It && !Its; ++It)
        if (It->GetFName() == GardenName && It->GetWorld() == GetWorld() && It->GetStaticMesh() && It->GetInstanceCount() > 0) Its = *It;
    if (!Its) return false;
    Garden = Its;
    const FBox Box = Its->GetStaticMesh()->GetBoundingBox();
    const int32 First = Walls.Num();
    const bool bBacks = bOnWall && CVarWallsBacks.GetValueOnGameThread() != 0;
    int32 Backs = 0;
    struct FPiece { FVector A, B, Out; double Long, High; int32 Next = INDEX_NONE; bool bFirst = true; };
    for (const double Side : {1., -1.})
    {
        TArray<FPiece> Pieces;
        for (int32 K = 0; K < Its->GetInstanceCount(); ++K)
        {
            FTransform T;
            if (!Its->GetInstanceTransform(K, T, true)) continue;
            // From its left end to its right one, for whoever stands before that side.
            const double X = Side > 0. ? Box.Max.X : Box.Min.X;
            FPiece Is;
            Is.Out = (T.GetUnitAxis(EAxis::X) * Side).GetSafeNormal2D();
            Is.A = T.TransformPosition(FVector(X, Side > 0. ? Box.Max.Y : Box.Min.Y, 0.));
            Is.B = T.TransformPosition(FVector(X, Side > 0. ? Box.Min.Y : Box.Max.Y, 0.));
            Is.Long = FVector::Dist2D(Is.A, Is.B);
            Is.High = Box.Max.Z * T.GetScale3D().Z;
            if (Is.Long > 60.) Pieces.Add(Is);
        }
        // Pieces that go on in one line, on level ground and equally high, are one wall.
        for (int32 I = 0; I < Pieces.Num(); ++I)
            for (int32 J = 0; J < Pieces.Num(); ++J)
            {
                FPiece& This = Pieces[I];
                FPiece& That = Pieces[J];
                if (I == J || !That.bFirst || FVector::DistSquared2D(This.B, That.A) > 144. || FMath::Abs(This.B.Z - That.A.Z) > 4. || FMath::Abs(This.High - That.High) > 5. || (This.Out | That.Out) < .9998) continue;
                This.Next = J;
                That.bFirst = false;
                break;
            }
        for (const FPiece& Start : Pieces)
        {
            if (!Start.bFirst) continue;
            // Its other side looks away from the road, at yards or at nothing.
            double Here = 0., There = 0.;
            const FVector Middle = (Start.A + Start.B) * .5;
            PalmBeachTraffic::OnCarriageway(Middle.X + Start.Out.X * 300., Middle.Y + Start.Out.Y * 300., &Here);
            PalmBeachTraffic::OnCarriageway(Middle.X - Start.Out.X * 300., Middle.Y - Start.Out.Y * 300., &There);
            const bool bBack = Here > There + 100.;
            if (bBack && !bBacks) continue;
            FWall* Wall = nullptr;
            for (const FPiece* Each = &Start; Each; Each = Each->Next == INDEX_NONE ? nullptr : &Pieces[Each->Next])
            {
                if (!Wall || Wall->On.Long + Each->Long > Longest)
                {
                    Wall = &Add(*Its, Each->Out, Each->A);
                    Wall->bGarden = true;
                    Wall->bBack = bBack;
                    Wall->Later = bBack ? FPlatformTime::Seconds() + 8. : 0.;
                    Backs += bBack ? 1 : 0;
                    Wall->On.bEdge = true;
                    Wall->On.High = float(Each->High);
                }
                Wall->Joints.Add(Wall->On.Long);
                Wall->Ridges.Add(Each->A.Z + Each->High);
                Wall->On.Long += float(Each->Long);
            }
        }
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_WALLS garden pieces=%d walls=%d backs=%d"), Its->GetInstanceCount(), Walls.Num() - First - Backs, Backs);
    return true;
}

void UPalmWalls::Shops(FWall& Wall) const
{
    const UPalmWestEnd* const West = GetWorld()->GetSubsystem<UPalmWestEnd>();
    double Near = 1.e9;
    const FVector Middle = Wall.At.TransformPosition(FVector(0., -Wall.On.Long * .5, 0.));
    if (West)
        for (const FPalmShopSite& Site : West->Sites())
        {
            Near = FMath::Min(Near, FVector::Dist2D(Site.At.GetLocation(), Middle));
            const FVector Its = Wall.At.InverseTransformPosition(Site.At.GetLocation());
            if (FMath::Abs(Its.X) > 170. || (Site.At.GetUnitAxis(EAxis::X) | Wall.At.GetUnitAxis(EAxis::X)) < .9) continue;
            // It is six metres wide; some have pictures on the bare wall to their right.
            const FPalmWallBox Box{float(-Its.Y) - 330.f, -40.f, float(-Its.Y) + (Site.Gap > 0.f ? 320.f + Site.Gap : 330.f), 345.f};
            if (Box.R1 > 0.f && Box.R0 < Wall.On.Long) Wall.On.Not.Add(Box);
        }
    // Where there are small shops there are people with paste and paint. Elsewhere only the rain has been.
    const float Much = FMath::Clamp(CVarWallsMuch.GetValueOnGameThread(), 0.f, 2.f), Busy = FMath::Max(Wall.bAlley ? .6f : 0.f, FMath::GetMappedRangeValueClamped(FVector2f(5500.f, 16000.f), FVector2f(1.f, .12f), float(Near)));
    Wall.On.Bills = Much * Busy * (Wall.bGarden ? 1.f : .9f);
    Wall.On.Paint = Much * Busy * (Wall.bGarden ? 1.f : .6f);
    Wall.On.Dirt = Wall.bGarden ? FMath::Lerp(.55f, 1.f, Busy) : 1.f;
    if (Wall.bShutter) { Wall.On.Bills = 0.f; Wall.On.Paint = Much; Wall.On.Dirt = 1.25f; return; }
    if (Wall.bAlley && !Wall.bGarden) Wall.On.Vast = 1.7f;
    // Behind it nobody puts up bills for those who drive by, but whoever has a can is left alone there.
    if (Wall.bBack) { Wall.On.Bills *= .3f; Wall.On.Paint = Much * FMath::Max(Busy, .7f); }
    if (bOnWall && CVarWallsCoat.GetValueOnGameThread())
    {
        Wall.On.Coat = !Wall.bGarden ? FPalmWallStretch::Bare : Busy > .35f ? FPalmWallStretch::Plots : FPalmWallStretch::Worn;
        Wall.On.Cracks = Wall.bGarden ? 1.f : Wall.bAlley ? .8f : .45f;
    }
    const FIntPoint Ones = LargeOnes(Wall.At, Wall.On.Long);
    Wall.On.Place = MuralPlace(Wall.At);
    Wall.On.bOther = IsOther(Wall.At);
    Wall.On.Along = float(Wall.At.GetLocation() | -Wall.At.GetUnitAxis(EAxis::Y));
    Wall.On.Big = Ones.X;
    Wall.On.Bigs = Ones.Y;
}

UPalmWalls::EHit UPalmWalls::Ask(const FWall& Wall, float R, float U, float From, float To, FDepth& Met)
{
    FHitResult Hit;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(PalmWalls), true);
    for (const TWeakObjectPtr<UPrimitiveComponent>& Each : Unseen) if (const UPrimitiveComponent* const Its = Each.Get()) Params.AddIgnoredComponent(Its);
    const FVector A = Wall.At.TransformPosition(FVector(From, -R, U)), B = Wall.At.TransformPosition(FVector(To, -R, U));
    Met = FDepth();
    for (int32 Again = 0; ; ++Again)
    {
        ++Rays;
        if (!GetWorld()->LineTraceSingleByObjectType(Hit, A, B, FCollisionObjectQueryParams(ECC_WorldStatic), Params))
        {
            if (!Wall.bBlind) return EHit::Air;
            Met = {0.f, Wall.House.Get()};
            return EHit::Wall;
        }
        UPrimitiveComponent* const Its = Hit.GetComponent();
        // Fences that nobody sees are looked through.
        if (Its && Its != Wall.House.Get() && Again < 3 && Unseen.Num() < 64 && !IsSeen(*Its)) { Unseen.Add(Its); Params.AddIgnoredComponent(Its); continue; }
        break;
    }
    Met.Out = From - FMath::Sign(From - To) * Hit.Distance;
    if (Hit.bStartPenetrating || FMath::Abs(Hit.ImpactNormal | Wall.At.GetUnitAxis(EAxis::X)) < (Wall.bShutter ? .6 : .985)) return EHit::Other;
    Met.Its = Hit.GetComponent();
    if (Met.Its && Wall.Parts.ContainsByPredicate([&Met](const TWeakObjectPtr<UPrimitiveComponent>& Part) { return Part == Met.Its; })) Met.Its = Wall.House.Get();
    return Met.Its && Met.Its == Wall.Of.Get() ? EHit::Wall : EHit::Other;
}

float UPalmWalls::OffOf(const FWall& Wall) const
{
    return Wall.bGarden ? .45f : Wall.bShutter ? 2.3f : Wall.bAlley ? .7f : 1.4f;
}

bool UPalmWalls::IsFlat(const FWall& Wall, float Out) const
{
    // Where it swells out farther than the pictures lie before it they would be in it.
    const float Swells = Out - Wall.Plane;
    return Swells > -.8f && Swells < (bMurals ? FMath::Min(.8f, OffOf(Wall) - .05f) : .8f);
}

bool UPalmWalls::Survey(FWall& Wall)
{
    const UWorld& World = *GetWorld();
    if (!Wall.bGarden && !Wall.bAlley)
    {
        // Of a house only what can be seen from a road.
        double Away = 1.e9;
        for (const double Part : {.08, .5, .92})
        {
            double Its = 1.e9;
            const FVector At = Wall.At.TransformPosition(FVector(150., -Wall.On.Long * Part, 0.));
            PalmBeachTraffic::OnCarriageway(At.X, At.Y, &Its);
            Away = FMath::Min(Away, Its);
        }
        if (Away > OffRoad) return false;
    }
    const FCollisionQueryParams Params(SCENE_QUERY_STAT(PalmWallsGround), true);
    // The ground before it: the lowest of some places, for a planter may stand at one of them.
    double Ground = 1.e9;
    int32 Found = 0;
    for (const double Part : {.06, .3, .5, .7, .94})
    {
        FHitResult Hit;
        const FVector From = Wall.At.TransformPosition(FVector(Wall.bGarden ? 45. : 65., -Wall.On.Long * Part, Wall.bBack ? FMath::Max(170., Wall.On.High - 30.) : 170.));
        ++Rays;
        if (!World.LineTraceSingleByObjectType(Hit, From, From - FVector(0., 0., 460.), FCollisionObjectQueryParams(ECC_WorldStatic), Params) || Hit.bStartPenetrating) continue;
        Ground = FMath::Min(Ground, Hit.ImpactPoint.Z);
        ++Found;
    }
    if (Found == 0) return false;
    const FVector Was = Wall.At.GetLocation();
    const float Up = float(Ground - 1. - Was.Z);
    Wall.At.SetLocation(FVector(Was.X, Was.Y, Ground - 1.));
    if (Wall.bGarden) Wall.On.High -= Up;
    Wall.Top = Wall.On.High;
    for (TArray<FPalmWallBox>* const All : {&Wall.On.Not, &Wall.On.Sills}) for (FPalmWallBox& Box : *All) { Box.U0 -= Up; Box.U1 -= Up; }
    if (Wall.On.High < 90.f) return false;
    // Behind it is a pit until somebody fills that: then it is not twice as high as before.
    if (Wall.bBack && Wall.On.High > 290.f) { Wall.Later = FPlatformTime::Seconds() + 4.; return false; }
    if (Wall.bShutter) return Shutter(Wall);

    // Its plane: what most of some rays agree on, be it the house or what stands before it now.
    TArray<FDepth> Depths;
    for (const float U : {.3f, .55f, .8f}) for (int32 K = 0; K < 9; ++K)
    {
        FDepth Met;
        Ask(Wall, Wall.On.Long * (K + .5f) / 9.f, FMath::Min(Wall.On.High, 280.f) * U, Before, -40.f, Met);
        if (Met.Its && (!Wall.bGarden || Met.Its == Wall.House.Get())) Depths.Add(Met);
    }
    const FDepth* Common = nullptr;
    int32 Most = 0;
    for (const FDepth& D : Depths)
    {
        int32 Same = 0;
        for (const FDepth& E : Depths) Same += E.Its == D.Its && FMath::Abs(D.Out - E.Out) < .6f ? 1 : 0;
        if (Same > Most) { Most = Same; Common = &D; }
    }
    if (Most < 2 && (!Wall.bGarden || Wall.bAlley)) return false;
    if (Wall.bAlley && Common->Its != Wall.House.Get()) return false;
    if (Most < 2)
    {
        // Its upper tenth is the cap.
        Wall.bBlind = true;
        Wall.On.High *= .92f;
    }
    Wall.Plane = Most < 2 ? 0.f : Common->Out;
    // Of those that agree the one farthest out: what lies before that lies before all of them, and no farther from the others than it might before. Before a house they lie far enough out as it is.
    if (bMurals && Most >= 2 && OffOf(Wall) < .85f) for (const FDepth& D : Depths) if (D.Its == Common->Its && FMath::Abs(D.Out - Common->Out) < .6f) Wall.Plane = FMath::Max(Wall.Plane, D.Out);
    if (Most >= 2 && Common->Its != Wall.House.Get())
    {
        // A ground floor of its own, with broad frames round its windows and a base.
        Wall.Of = Common->Its;
        for (FPalmWallBox& Box : Wall.On.Not) Box = {Box.R0 - 10.f, Box.U0 - 8.f, Box.R1 + 10.f, Box.U1 + 10.f};
        for (FPalmWallBox& Box : Wall.On.Sills) Box.U0 -= 8.f;
        Wall.On.Step = 24.f;
        Wall.On.Floor = 395.f;
    }

    // How much room there is before it. What only looks at the back of the garden wall is seen by nobody.
    float Room = 0.f;
    for (const float Part : {.25f, .5f, .75f})
    {
        FHitResult Hit;
        const FVector From = Wall.At.TransformPosition(FVector(Wall.Plane + 50., -Wall.On.Long * Part, 130.)), To = Wall.At.TransformPosition(FVector(Wall.Plane + 1600., -Wall.On.Long * Part, 130.));
        ++Rays;
        const bool bHit = World.LineTraceSingleByObjectType(Hit, From, To, FCollisionObjectQueryParams(ECC_WorldStatic), Params);
        if (bHit && !Wall.bGarden && Garden.IsValid() && Hit.GetComponent() && Hit.GetComponent()->GetOwner() == Garden->GetOwner()) continue;
        Room = FMath::Max(Room, bHit ? Hit.bStartPenetrating ? 0.f : Hit.Distance + 50.f : 1600.f);
    }
    if (Room < 170.f) return false;
    if (!Wall.bGarden && Room < 1000.f)
    {
        // An alley: hardly a bill, but whoever has a can goes there.
        Wall.On.Paint *= 2.f;
        Wall.On.Dirt = 1.25f;
    }
    if (Wall.bAlley && !Wall.bGarden)
        // Over the ground floor runs a ledge: up to there it goes, and from there the rain comes down. Where they look first there may be a pipe.
        for (const float Aside : {0.f, -42.f, 42.f})
        {
            float U = Wall.On.High;
            FDepth Met;
            while (U < 450.f && Ask(Wall, Wall.Clear + Aside, U, Wall.Plane + Before, Wall.Plane - 12.f, Met) == EHit::Wall && IsFlat(Wall, Met.Out)) U += 6.f;
            if (U < Wall.On.High + 3.f) continue;
            Wall.On.bEdge = U < 450.f && Met.Out > Wall.Plane + 1.5f;
            if (Wall.On.bEdge) Wall.On.High = U - 6.f;
            break;
        }
    // Up to where it is even; on top of a garden wall lies a narrower cap.
    if (Wall.bGarden)
        for (FDepth Met; Wall.On.High > 90.f; Wall.On.High -= 3.f)
        {
            if (Ask(Wall, Wall.On.Long * .31f, Wall.On.High, Before, Wall.Plane - 12.f, Met) == EHit::Wall && IsFlat(Wall, Met.Out)) break;
            if (Ask(Wall, Wall.On.Long * .73f, Wall.On.High, Before, Wall.Plane - 12.f, Met) == EHit::Wall && IsFlat(Wall, Met.Out)) break;
        }
    // Its pieces follow the ground, and some end a few centimetres lower: over those there is air.
    for (int32 K = 0; K < Wall.Joints.Num() && Wall.On.High > 90.f; ++K)
    {
        const float R0 = Wall.Joints[K], R1 = K + 1 < Wall.Joints.Num() ? Wall.Joints[K + 1] : Wall.On.Long;
        const auto Even = [&](float U) { FDepth Met; return Ask(Wall, FMath::Lerp(R0, R1, .43f), U, Before, Wall.Plane - 12.f, Met) == EHit::Wall && IsFlat(Wall, Met.Out); };
        float Good = Wall.On.High - 14.f, Bad = Wall.On.High;
        if (Even(Bad) || !Even(Good)) continue;
        for (int32 Turns = 0; Turns < 4; ++Turns) { const float Mid = (Good + Bad) * .5f; (Even(Mid) ? Good : Bad) = Mid; }
        Wall.On.Gaps.Add({R0, Good, R1, Wall.On.High + 5.f});
    }
    if (bOnWall && Wall.Ridges.Num() && Wall.Ridges.Num() == Wall.Joints.Num() && CVarWallsCoat.GetValueOnGameThread()) Crown(Wall);
    return Wall.On.High > 90.f;
}

void UPalmWalls::Crown(FWall& Wall)
{
    // They are all of one shape: how one of them leans back up there, seen from its end, does for the others. Something may stand before the first.
    const int32 Many = Wall.Joints.Num();
    const auto End = [&](int32 K) { return K + 1 < Many ? Wall.Joints[K + 1] : Wall.On.Long; };
    const double Foot = Wall.At.GetLocation().Z;
    TArray<FVector2f>& Line = Wall.On.Crown;
    const auto Follow = [&](int32 K)
    {
        const float R = FMath::Lerp(Wall.Joints[K], End(K), .43f), Ridge = float(Wall.Ridges[K] - Foot);
        Line.Reset();
        for (float Down = 24.f; Down > .4f; Down -= .6f)
        {
            FDepth Met;
            if (Ask(Wall, R, Ridge - Down, Wall.Plane + Before, Wall.Plane - 24.f, Met) == EHit::Air) break;
            const float Back = Met.Out - Wall.Plane;
            if (Back > .8f || (Line.Num() && Back > Line.Last().Y + .5f)) return false;
            if (Back > -.4f) Line.Reset();
            Line.Add(FVector2f(-Down, FMath::Min(Back, 0.f)));
        }
        return Line.Num() > 3 && Line.Last().Y < -3.f;
    };
    if (!Follow(Many / 2) && !Follow(0) && !Follow(Many - 1)) { Line.Reset(); return; }
    Straighten(Line, .2f);
    // A little higher than it is, or its edges would come through.
    for (FVector2f& Each : Line) Each.X += .35f;
    for (int32 K = 0; K < Many; ++K) if (End(K) - Wall.Joints[K] > 60.f) Wall.On.Caps.Add(FVector3f(Wall.Joints[K], End(K), float(Wall.Ridges[K] - Foot)));
}

void UPalmWalls::Frame(FWall& Wall, const FVector2f& Piece)
{
    // Some lines across meet every window and every door, and from the middle of each another one goes up and down.
    constexpr int32 Across = 12, Many = 3;
    constexpr float Lines[Many] = {150.f, 240.f, 290.f};
    const float Step = (Piece.Y - Piece.X) / Across;
    const auto IsEven = [&](const FVector2f& P) { FDepth Met; return Ask(Wall, P.X, P.Y, Wall.Plane + Before, Wall.Plane - 14.f, Met) == EHit::Wall && IsFlat(Wall, Met.Out); };
    const auto Edge = [&](FVector2f Good, FVector2f Bad)
    {
        for (int32 Turns = 0; Turns < 4; ++Turns) { const FVector2f Mid = (Good + Bad) * .5f; (IsEven(Mid) ? Good : Bad) = Mid; }
        return Good;
    };
    const auto At = [&](int32 I) { return Piece.X + (I + .5f) * Step; };
    bool Free[Many][Across], bAll[Across];
    for (bool& bIt : bAll) bIt = true;
    for (int32 L = 0; L < Many; ++L) for (int32 I = 0; I < Across; ++I) bAll[I] &= Free[L][I] = IsEven(FVector2f(At(I), Lines[L]));
    for (int32 I = 0; I < Across; ++I)
    {
        if (bAll[I]) continue;
        const int32 From = I;
        int32 Shut[Many] = {}, First[Many] = {}, Last[Many] = {}, L = 0;
        for (; I < Across && !bAll[I]; ++I)
            for (int32 K = 0; K < Many; ++K) if (!Free[K][I]) { if (Shut[K]++ == 0) First[K] = I; Last[K] = I; }
        for (int32 K = 1; K < Many; ++K) if (Shut[K] > Shut[L]) L = K;
        const float U = Lines[L], R0 = From > 0 ? Edge(FVector2f(At(From - 1), U), FVector2f(At(First[L]), U)).X : Piece.X, R1 = I < Across ? Edge(FVector2f(At(I), U), FVector2f(At(Last[L]), U)).X : Piece.Y, R = (R0 + R1) * .5f;
        float U0 = U, U1 = U;
        while (U1 < Wall.On.High && !IsEven(FVector2f(R, U1 + 20.f))) U1 += 20.f;
        U1 = U1 < Wall.On.High ? Edge(FVector2f(R, U1 + 20.f), FVector2f(R, U1)).Y : Wall.On.High;
        while (U0 > 24.f && !IsEven(FVector2f(R, U0 - 20.f))) U0 -= 20.f;
        const bool bDoor = U0 <= 24.f;
        if (!bDoor) U0 = Edge(FVector2f(R, U0 - 20.f), FVector2f(R, U0)).Y;
        // Frames and sills reach a little farther.
        const FPalmWallBox Box{R0 - 14.f, bDoor ? -20.f : U0 - 16.f, R1 + 14.f, U1 + 10.f};
        Wall.On.Not.Add(Box);
        if (!bDoor) Wall.On.Sills.Add(Box);
    }
}

bool UPalmWalls::Shutter(FWall& Wall)
{
    // Along a line at the height of a belt most rays go in as far as the slats; something may stand before some of them.
    constexpr float Line = 125.f, Step = 12.f, Farthest = -70.f;
    TArray<FVector2f> Row;
    for (float R = 6.f; R < Wall.On.Long; R += Step)
    {
        FDepth Met;
        if (Ask(Wall, R, Line, Before, Farthest, Met) == EHit::Wall) Row.Add(FVector2f(R, Met.Out));
    }
    float Deep = 0.f, Left = 0.f, Right = 0.f;
    int32 Most = 0;
    for (const FVector2f& D : Row)
    {
        if (D.Y > -12.f) continue;      // the wall itself
        int32 Same = 0;
        float First = 1.e6f, Last = 0.f;
        for (const FVector2f& E : Row) if (FMath::Abs(E.Y - D.Y) < Folds) { ++Same; First = FMath::Min(First, E.X); Last = FMath::Max(Last, E.X); }
        if (Same > Most) { Most = Same; Deep = D.Y; Left = First; Right = Last; }
    }
    if (Most < 18) return false;
    const auto IsIt = [&](float R, float U) { FDepth Met; return Ask(Wall, R, U, Before, Farthest, Met) != EHit::Air && FMath::Abs(Met.Out - Deep) < Folds; };
    // Its edges, and up to the box into which it rolls.
    const auto Edge = [&](float Good, float Bad, bool bUp, float At)
    {
        for (int32 Turns = 0; Turns < 4; ++Turns) { const float Mid = (Good + Bad) * .5f; (IsIt(bUp ? At : Mid, bUp ? Mid : At) ? Good : Bad) = Mid; }
        return Good;
    };
    const FVector2f* Middle = nullptr;
    for (const FVector2f& D : Row) if (FMath::Abs(D.Y - Deep) < Folds && (!Middle || FMath::Abs(D.X - (Left + Right) * .5f) < FMath::Abs(Middle->X - (Left + Right) * .5f))) Middle = &D;
    Left = Edge(Left, Left - Step, false, Line);
    Right = Edge(Right, Right + Step, false, Line);
    float High = Line;
    while (High < 420.f && IsIt(Middle->X, High + 9.f)) High += 9.f;
    High = Edge(High, High + 9.f, true, Middle->X);
    FHitResult Hit;
    const FVector From = Wall.At.TransformPosition(FVector(50., -Middle->X, 130.));
    ++Rays;
    if (GetWorld()->LineTraceSingleByObjectType(Hit, From, From + Wall.At.GetUnitAxis(EAxis::X) * 200., FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(SCENE_QUERY_STAT(PalmWalls), true))) return false;
    Wall.Clear = Middle->X - Left;
    Wall.Plane = Deep;
    Wall.On.Long = Right - Left;
    Wall.On.High = High;
    Wall.At.SetLocation(Wall.At.TransformPosition(FVector(0., -Left, 0.)));
    return Wall.On.High > 150.f && Wall.On.Long > 200.f;
}

bool UPalmWalls::Slats(FWall& Wall, double Until)
{
    constexpr float Step = 1.1f;
    TArray<FVector2f>& All = Wall.On.Slats;
    const int32 Many = FMath::CeilToInt32(Wall.On.High / Step) + 1;
    for (int32 Nth = 1; Wall.Asked < Many; ++Wall.Asked, ++Nth)
    {
        if ((Nth & 7) == 0 && FPlatformTime::Seconds() > Until) return false;
        const float U = FMath::Min(Wall.Asked * Step, Wall.On.High);
        FDepth Met;
        const bool bIt = Ask(Wall, Wall.Clear, FMath::Max(U, .4f), Wall.Plane + Before, Wall.Plane - 14.f, Met) != EHit::Air && FMath::Abs(Met.Out - Wall.Plane) < 2.f * Folds;
        All.Add(FVector2f(U, bIt ? Met.Out : All.Num() ? All.Last().Y : Wall.Plane));
    }
    float Most = All[0].Y, Least = Most;
    for (const FVector2f& Each : All) { Most = FMath::Max(Most, Each.Y); Least = FMath::Min(Least, Each.Y); }
    for (FVector2f& Each : All) Each.Y -= Most;
    Wall.Plane = Most;
    Straighten(All, .22f);
    UE_LOG(LogTemp, Display, TEXT("PALM_WALLS shutter y=%.0f long=%.0f high=%.0f folds_cm=%.1f lines=%d picture=%d"), Wall.At.GetLocation().Y, Wall.On.Long, Wall.On.High, Most - Least, All.Num(), Wall.On.Big);
    return true;
}

bool UPalmWalls::Below(const FWall& Wall, float R, float Out, float& Up, const UMaterialInterface** Of)
{
    FHitResult Hit;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(PalmWallsGround), true);
    Params.bReturnFaceIndex = Of != nullptr;
    for (const TWeakObjectPtr<UPrimitiveComponent>& Each : Unseen) if (const UPrimitiveComponent* const Its = Each.Get()) Params.AddIgnoredComponent(Its);
    const FVector From = Wall.At.TransformPosition(FVector(Wall.Plane + Out, -R, 75.));
    for (int32 Again = 0; ; ++Again)
    {
        ++Rays;
        if (!GetWorld()->LineTraceSingleByObjectType(Hit, From, From - FVector(0., 0., 150.), FCollisionObjectQueryParams(ECC_WorldStatic), Params)) return false;
        // It may begin in the middle of something that nobody sees.
        UPrimitiveComponent* const Its = Hit.GetComponent();
        if (!Hit.bStartPenetrating || !Its || Again > 2 || Unseen.Num() > 63 || IsSeen(*Its)) break;
        Unseen.Add(Its);
        Params.AddIgnoredComponent(Its);
    }
    if (Hit.bStartPenetrating || Hit.ImpactNormal.Z < .985) return false;
    Up = float(Hit.ImpactPoint.Z - Wall.At.GetLocation().Z);
    if (Of)
    {
        // Others may have put a copy of its material on each part, with settings of its own. Grass is none of these.
        const UMeshComponent* const Its = Cast<UMeshComponent>(Hit.GetComponent());
        int32 Section = 0;
        const UMaterialInterface* Found = Its && Hit.FaceIndex != INDEX_NONE ? Its->GetMaterialFromCollisionFaceIndex(Hit.FaceIndex, Section) : nullptr;
        if (Its && !Found) Found = Its->GetMaterial(0);
        for (const UMaterialInstanceDynamic* Copy = Cast<UMaterialInstanceDynamic>(Found); Copy && Copy->Parent; Copy = Cast<UMaterialInstanceDynamic>(Found)) Found = Copy->Parent;
        *Of = Found;
    }
    return true;
}

void UPalmWalls::FindStreets()
{
    // Those by the sea are known from the start, and those of the back streets when somebody has measured them.
    struct FStrip { FVector From, To; };
    TArray<FStrip> New;
    TArray<FVector2D> Sands;
    const int32 Many = PalmBeachWalk::StripCount();
    if (Trodden.Num() < Many) Trodden.SetNumZeroed(Many);
    for (int32 I = 0; I < Many; ++I)
    {
        FStrip Is;
        float Half = 0.f;
        bool bSand = false;
        if (!PalmBeachWalk::Strip(I, Is.From, Is.To, Half, bSand)) continue;
        if (bSand) Sands.Add(FVector2D(Is.From));
        else if (!Trodden[I] && Half > 20.f) { Trodden[I] = true; New.Add(Is); }
    }
    if (New.IsEmpty()) return;
    constexpr double Wide = Squares * FPalmWallField::Stride;
    const int32 First = Walls.Num();
    TMap<FIntPoint, int32> Pieces;
    for (const FStrip& Strip : New)
        for (double Long = FVector::Dist2D(Strip.From, Strip.To), Came = FMath::Min(60., Long * .5); Came < Long; Came += 400.)
        {
            const FVector At = FMath::Lerp(Strip.From, Strip.To, Came / Long);
            const FIntPoint Piece(FMath::FloorToInt32(At.X / Wide), FMath::FloorToInt32(At.Y / Wide));
            int32& Which = Pieces.FindOrAdd(Piece, INDEX_NONE);
            if (Which == INDEX_NONE)
            {
                Which = Walls.AddDefaulted();
                FWall& Made = Walls[Which];
                Made.bOpen = true;
                Made.On.Long = float(Wide);
                Made.At = FTransform(FVector(Piece.X * Wide, (Piece.Y + 1) * Wide, At.Z));
            }
            FWall& Wall = Walls[Which];
            const FVector Its = Wall.At.InverseTransformPosition(At);
            Wall.Due.Add({float(-Its.Y), float(Its.X), float(Its.Z), INDEX_NONE});
        }
    for (int32 I = First; I < Walls.Num(); ++I)
    {
        FWall& Wall = Walls[I];
        const FVector Middle = Wall.At.TransformPosition(FVector(Wide * .5, Wide * -.5, 0.));
        double Least = 1.e30;
        for (const FVector2D& Sand : Sands) Least = FMath::Min(Least, FVector2D::DistSquared(Sand, FVector2D(Middle)));
        Wall.On.Field.Sand = float(FMath::Clamp(1.2 - FMath::Sqrt(Least) / 13000., .05, 1.));
        Wall.On.Dirt = FMath::Lerp(1.f, .75f, Wall.On.Field.Sand);
        Wall.On.Along = float(Middle.Y);
        // What a garden wall looks after itself is left out.
        for (int32 K = 0; K < First; ++K)
        {
            const FWall& Other = Walls[K];
            if (!Other.bGarden || Other.bBack || FVector::DistSquared2D(Other.At.GetLocation(), Middle) > FMath::Square(Wide * 1.5 + Longest)) continue;
            FBox Box(ForceInit);
            constexpr double Far = FPalmWallStretch::Reach + FPalmWallStretch::Rows * FPalmWallStretch::Stride + 40.;
            for (const FVector& End : {FVector(-20., 20., 0.), FVector(Far, 20., 0.), FVector(-20., -Other.On.Long - 20., 0.), FVector(Far, -Other.On.Long - 20., 0.)}) Box += Wall.At.InverseTransformPosition(Other.At.TransformPosition(End));
            if (Box.Max.X > -FPalmWallField::Stride && Box.Min.X < Wide + FPalmWallField::Stride && Box.Max.Y > -Wide - FPalmWallField::Stride && Box.Min.Y < FPalmWallField::Stride) Wall.On.Not.Add({float(-Box.Max.Y), float(Box.Min.X), float(-Box.Min.Y), float(Box.Max.X)});
        }
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_WALLS streets strips=%d pieces=%d"), New.Num(), Walls.Num() - First);
}

bool UPalmWalls::Tread(FWall& Wall, double Until)
{
    FPalmWallField& Field = Wall.On.Field;
    if (Wall.Asked == INDEX_NONE)
    {
        Wall.Asked = 0;
        Field.Across = Field.Deep = Squares + 3;
        Field.R0 = Field.Out0 = -Field.Stride;
        Field.High.Init(FPalmWallStretch::Nowhere, Field.Across * Field.Deep);
        Wall.Cells.Init(0, Field.High.Num());
        // Others measure their ways one after the other. Where one of those before has been walked on to here, all that is done.
        for (const FWall& Other : Walls)
            if (Other.bOpen && &Other != &Wall && Other.On.Field.High.Num() == Field.High.Num() && FVector::DistSquared2D(Other.At.GetLocation(), Wall.At.GetLocation()) < 1.)
                for (int32 Corner = 0; Corner < Field.High.Num(); ++Corner) Wall.Cells[Corner] |= Other.On.Field.High[Corner] > FPalmWallStretch::Nowhere ? 1 : 0;
    }
    for (int32 Nth = 1; Wall.Asked < Wall.Due.Num(); ++Wall.Asked, ++Nth)
    {
        if ((Nth & 7) == 0 && FPlatformTime::Seconds() > Until) return false;
        const FWall::FStep Step = Wall.Due[Wall.Asked];
        const bool bStart = Step.Corner == INDEX_NONE;
        const FVector At = Wall.At.TransformPosition(FVector(Step.Out, -Step.R, 0.));
        float Up = 0.f;
        const UMaterialInterface* Of = nullptr;
        if (!bStart && (PalmBeachTraffic::OnCarriageway(At.X, At.Y) || Wall.On.Not.ContainsByPredicate([&Step](const FPalmWallBox& No) { return Step.R > No.R0 && Step.R < No.R1 && Step.Out > No.U0 && Step.Out < No.U1; }))) continue;
        // A kerb, a step or something that stands there, and it ends. Their ways are straight from one end to the other, and by the sea the path under them is not.
        if (!Below(Wall, Step.R, Step.Out, Up, &Of) || !Of || FMath::Abs(Up - Step.Up) > (bStart ? 45.f : 6.f)) continue;
        const float X = (Step.R - Field.R0) / Field.Stride, Y = (Step.Out - Field.Out0) / Field.Stride;
        const int32 I = bStart ? FMath::FloorToInt32(X) : Step.Corner % Field.Across, Line = bStart ? FMath::FloorToInt32(Y) : Step.Corner / Field.Across;
        const auto Next = [&](int32 Nx, int32 Ny)
        {
            const int32 Corner = Ny * Field.Across + Nx;
            if (Nx < 0 || Ny < 0 || Nx >= Field.Across || Ny >= Field.Deep || Wall.Cells[Corner]) return;
            Wall.Cells[Corner] = 1;
            Wall.Due.Add({Field.R0 + Nx * Field.Stride, Field.Out0 + Ny * Field.Stride, Up, Corner});
        };
        if (bStart)
        {
            Paved.AddUnique(Of);
            for (const FIntPoint& To : {FIntPoint(0, 0), FIntPoint(1, 0), FIntPoint(0, 1), FIntPoint(1, 1)}) Next(I + To.X, Line + To.Y);
            continue;
        }
        if (!Paved.Contains(Of)) continue;
        Field.High[Step.Corner] = Up;
        ++Wall.Free;
        for (const FIntPoint& To : {FIntPoint(-1, 0), FIntPoint(1, 0), FIntPoint(0, -1), FIntPoint(0, 1)}) Next(I + To.X, Line + To.Y);
    }
    Wall.Due.Empty();
    Wall.Cells.Empty();
    if (Wall.Free < 6) Wall.Is = FWall::Bare;
    return true;
}

void UPalmWalls::Upstairs(FWall& Wall)
{
    // The old wall goes on up there, behind the new ground floor if there is one; balconies, blinds and pipes may be before it.
    TArray<FPalmWallBox>& Sills = Wall.On.Sills;
    TArray<FDepth> Depths;
    TArray<int32> Whose;
    const TWeakObjectPtr<UPrimitiveComponent> Below = Wall.Of;
    Wall.Of = Wall.House;
    for (int32 I = 0; I < Sills.Num(); ++I)
    {
        const FPalmWallBox& Sill = Sills[I];
        if (Sill.U0 < Wall.On.High - 20.f) continue;
        const float Side = FMath::Min(14.f, (Sill.R1 - Sill.R0) * .3f);
        for (const FVector2f& P : {FVector2f(Sill.R0 + Side, Sill.U0 - 10.f), FVector2f(Sill.R1 - Side, Sill.U0 - 10.f), FVector2f((Sill.R0 + Sill.R1) * .5f, Sill.U0 - 60.f)})
        {
            FDepth Met;
            if (Ask(Wall, P.X, P.Y, Before, -40.f, Met) != EHit::Wall) continue;
            Depths.Add(Met);
            Whose.Add(I);
        }
    }
    Wall.Of = Below;
    float Plane = 0.f;
    int32 Most = 0;
    for (const FDepth& D : Depths)
    {
        int32 Same = 0;
        for (const FDepth& E : Depths) Same += FMath::Abs(D.Out - E.Out) < .6f ? 1 : 0;
        if (Same > Most) { Most = Same; Plane = D.Out; }
    }
    TArray<int32> Good;
    Good.SetNumZeroed(Sills.Num());
    for (int32 K = 0; K < Depths.Num(); ++K) Good[Whose[K]] += FMath::Abs(Depths[K].Out - Plane) < .6f ? 1 : 0;
    for (int32 I = Sills.Num() - 1; I >= 0; --I) if (Sills[I].U0 >= Wall.On.High - 20.f && Good[I] < 3) Sills.RemoveAt(I);
    if (Wall.On.Floor > 0.f) Wall.On.Over = Plane - Wall.Plane;
}

bool UPalmWalls::Look(FWall& Wall, double Until)
{
    if (Wall.bOpen) return Tread(Wall, Until);
    if (Wall.Asked == INDEX_NONE)
    {
        Wall.As = Wall.On;
        Wall.Stood = Wall.At.GetLocation();
        Wall.Of = Wall.House;
        Shops(Wall);
        if (!Wall.Of.IsValid() || !Survey(Wall)) { Wall.Is = FWall::Bare; return true; }
        Wall.Asked = 0;
    }
    if (Wall.bShutter) return Slats(Wall, Until);
    for (const int32 Was = Wall.Framed; Wall.Framed < Wall.Panes.Num(); ++Wall.Framed)
    {
        if (Wall.Framed > Was && FPlatformTime::Seconds() > Until) return false;
        Frame(Wall, Wall.Panes[Wall.Framed]);
    }
    const int32 Across = FMath::Max(1, FMath::CeilToInt32(Wall.On.Long / Grid)), Lines = FMath::Max(3, FMath::CeilToInt32((Wall.On.High - 26.f) / (Wall.bGarden ? Grid : Grid * 1.4f)) + 1), Many = Across * Lines;
    const float Wide = Wall.On.Long / Across, Tall = (Wall.On.High - 26.f) / (Lines - 1);
    const auto IsFree = [&](float R, float U, bool& bNone)
    {
        FDepth Met;
        const EHit Hit = Ask(Wall, R, U, Wall.Plane + Before, Wall.Plane - 14.f, Met);
        bNone = Hit == EHit::Air || Met.Out < Wall.Plane - .8f;
        return Hit == EHit::Wall && IsFlat(Wall, Met.Out);
    };
    if (Wall.Asked < Many)
    {
        if (Wall.Cells.Num() != Many) Wall.Cells.Init(0, Many);
        for (int32 Nth = 1; Wall.Asked < Many; ++Nth)
        {
            if ((Nth & 15) == 0 && FPlatformTime::Seconds() > Until) return false;
            const int32 I = Wall.Asked++;
            const float R = (I % Across + .5f) * Wide, U = 14.f + I / Across * Tall;
            if (Wall.On.Not.ContainsByPredicate([R, U](const FPalmWallBox& No) { return R > No.R0 && R < No.R1 && U > No.U0 && U < No.U1; })) { ++Wall.Shut; continue; }
            bool bNone = false;
            if (IsFree(R, U, bNone)) { ++Wall.Free; continue; }
            Wall.Cells[I] = bNone ? 2 : 1;
            ++(bNone ? Wall.Air : Wall.Shut);
        }
        // Cells side by side that are taken become one place to keep clear of, and so do the same ones a line higher. A coat of paint goes on behind what stands before
        // the wall and stops only where there is none.
        for (const bool bHoles : {false, true})
        {
            if (bHoles && Wall.On.Coat == FPalmWallStretch::Bare) break;
            TArray<FPalmWallBox>& To = bHoles ? Wall.Holes : Wall.Taken;
            const auto Is = [&](int32 Line, int32 X) { return Wall.Cells[Line * Across + X] > (bHoles ? 1 : 0); };
            for (int32 Line = 0; Line < Lines; ++Line)
                for (int32 X = 0; X < Across; ++X)
                {
                    if (!Is(Line, X)) continue;
                    const int32 From = X;
                    while (X + 1 < Across && Is(Line, X + 1)) ++X;
                    const FPalmWallBox Box{From * Wide, Line == 0 ? -5.f : 14.f + (Line - .5f) * Tall, (X + 1) * Wide, Line == Lines - 1 ? Wall.On.High + 5.f : 14.f + (Line + .5f) * Tall};
                    FPalmWallBox* const Below = To.FindByPredicate([&Box](const FPalmWallBox& B) { return B.R0 == Box.R0 && B.R1 == Box.R1 && FMath::Abs(B.U1 - Box.U0) < 1.f; });
                    if (Below) Below->U1 = Box.U1; else To.Add(Box);
                }
        }
        Wall.Cells.Empty();
    }
    // Their edges lie somewhere between two rays: a few more tell where, or a bill would reach round a corner and paint hang in a gate.
    const int32 Taken = Many + Wall.Taken.Num() * 2, All = Taken + Wall.Holes.Num() * 4;
    for (int32 Nth = 0; Wall.Asked < All; ++Wall.Asked, ++Nth)
    {
        if (Nth > 0 && FPlatformTime::Seconds() > Until) return false;
        const bool bHole = Wall.Asked >= Taken;
        const int32 Of = Wall.Asked - (bHole ? Taken : Many), Side = bHole ? Of & 3 : Of & 1;
        FPalmWallBox& Box = bHole ? Wall.Holes[Of / 4] : Wall.Taken[Of / 2];
        const bool bUp = Side > 1;
        float& Edge = Side == 0 ? Box.R0 : Side == 1 ? Box.R1 : Side == 2 ? Box.U0 : Box.U1;
        if (Edge < 1.f || Edge > (bUp ? Wall.On.High : Wall.On.Long) - 1.f) continue;
        const float Other = bUp ? (Box.R0 + Box.R1) * .5f : FMath::Clamp((Box.U0 + Box.U1) * .5f, 14.f, Wall.On.High - 12.f), Out = (Side & 1 ? .5f : -.5f) * (bUp ? Tall : Wide);
        float Good = Edge + Out, Bad = Edge - Out;
        for (int32 K = bHole ? 5 : 4; K > 0; --K)
        {
            const float Mid = (Good + Bad) * .5f;
            bool bNone = false;
            const bool bFree = IsFree(bUp ? Other : Mid, bUp ? Mid : Other, bNone);
            ((bHole ? !bNone : bFree) ? Good : Bad) = Mid;
        }
        Edge = Good;
    }
    // A wall that is hidden for the most part is not worth a mesh.
    if (Wall.Free * 12 < Wall.Free + Wall.Shut + Wall.Air || Wall.Free < 8) { Wall.Is = FWall::Bare; return true; }
    // The pavement before it: at the wall and as far out as anything lies.
    constexpr float Toe = 8.f, Span = FPalmWallStretch::Reach;
    TArray<FVector2f>& Ground = Wall.On.Ground;
    const int32 Steps = bOnWall && !Wall.bBack && CVarWallsGround.GetValueOnGameThread() ? FMath::Max(2, FMath::CeilToInt32(Wall.On.Long / 150.f)) : 0;
    if (Steps > 0 && Ground.Num() != Steps + 1) Ground.Init(FVector2f(FPalmWallStretch::Nowhere), Steps + 1);
    for (int32 Nth = 1; Wall.Asked - All < Ground.Num(); ++Wall.Asked, ++Nth)
    {
        if ((Nth & 7) == 0 && FPlatformTime::Seconds() > Until) return false;
        const int32 I = Wall.Asked - All;
        const float R = FMath::Clamp(Wall.On.Long * I / (Ground.Num() - 1), 3.f, Wall.On.Long - 3.f);
        float Here = 0.f, There = 0.f;
        // A kerb lies between them, or something stands on one of the two: then nobody knows.
        if (Below(Wall, R, Toe, Here) && Below(Wall, R, Span, There) && FMath::Abs(Here - There) < 5.f) Ground[I] = FVector2f(Here + (Here - There) * Toe / (Span - Toe), There);
    }
    TArray<float>& Walk = Wall.On.Walk;
    if (Walk.Num() == 0)
    {
        Settle(Ground);
        if (Steps > 0 && Wall.bGarden) Walk.Init(FPalmWallStretch::Nowhere, Ground.Num() * FPalmWallStretch::Rows);
    }
    // Then on towards the road, stride by stride, until there is a kerb or something in the way.
    for (int32 Nth = 1; Wall.Asked - All - Ground.Num() < Walk.Num(); ++Wall.Asked, ++Nth)
    {
        if ((Nth & 7) == 0 && FPlatformTime::Seconds() > Until) return false;
        const int32 K = Wall.Asked - All - Ground.Num(), I = K % Ground.Num(), Row = K / Ground.Num();
        const float Last = Row > 0 ? Walk[K - Ground.Num()] : Ground[I].Y;
        float Here = 0.f;
        if (Last > FPalmWallStretch::Nowhere && Below(Wall, FMath::Clamp(Wall.On.Long * I / (Ground.Num() - 1), 3.f, Wall.On.Long - 3.f), Span + (Row + 1) * FPalmWallStretch::Stride, Here) && FMath::Abs(Here - Last) < 4.f) Walk[K] = Here;
    }
    // Before a door and a shop somebody sweeps, and in a gate there is no wall that would hold anything.
    for (const TArray<FPalmWallBox>* const Each : {&Wall.On.Not, &Wall.On.Gaps, &Wall.Holes})
        for (const FPalmWallBox& Box : *Each) if (Box.U0 < 10.f && Box.U1 > 60.f) Wall.On.Doors.Add(FVector2f(Box.R0, Box.R1));
    Wall.On.Not.Append(Wall.Taken);
    Wall.On.Gaps.Append(Wall.Holes);
    Wall.Taken.Empty();
    Wall.Holes.Empty();
    if (!Wall.bGarden) Upstairs(Wall);
    return true;
}

void UPalmWalls::Plan(FWall& Wall)
{
    const FVector At = Wall.At.GetLocation();
    Wall.On.Seed = int32((uint32(FMath::RoundToInt32(At.X * .05)) * 73856093u ^ uint32(FMath::RoundToInt32(At.Y * .05)) * 19349663u ^ uint32(FMath::RoundToInt32(Wall.At.Rotator().Yaw)) * 83492791u) & 0x3fffffffu);
    Wall.On.bMurals = bMurals;
    // What others have screwed to it and no ray has met. There are thousands in the town: only those near this wall are turned its way.
    Wall.On.Front.Reset();
    const FBox Round = FBox(FVector(Wall.Plane, -Wall.On.Long, -1.e5), FVector(Wall.Plane + 41., 0., Wall.On.High)).TransformBy(Wall.At).ExpandBy(1.);
    if (!Wall.bOpen) for (const FBox& Each : FPalmWallBusy::In(GetWorld()))
    {
        if (!Round.Intersect(Each)) continue;
        const FBox Its = Each.InverseTransformBy(Wall.At);
        const FPalmWallBox Box{float(-Its.Max.Y), float(Its.Min.Z), float(-Its.Min.Y), float(Its.Max.Z)};
        if (Its.Max.X > Wall.Plane + 1. && Its.Min.X < Wall.Plane + 40. && Box.R1 > 0.f && Box.R0 < Wall.On.Long && Box.U0 < Wall.On.High) Wall.On.Front.Add(Box);
    }
    Wall.Made = MakeShared<FMade, ESPMode::ThreadSafe>();
    Wall.Is = FWall::Plans;
    // The houses are drawn a little coarser from afar, and the slats of a shutter as one even sheet: even its deepest fold lies before that.
    const float Off = Wall.bOpen ? 0.f : Wall.Plane + OffOf(Wall);
    // Over a wall towards the road or the alley there may grow something, where it hides no picture.
    const bool bVines = Blooms.Num() > 0 && Wall.bGarden && !Wall.bBack;
    const FVector Out = Wall.At.GetUnitAxis(EAxis::X);
    const int32 Line = FMath::RoundToInt32((At | Out) / 400.) * 7 + FMath::RoundToInt32(Out.Rotation().Yaw / 90.);
    const float Much = bVines ? FMath::Clamp(CVarWallsMuch.GetValueOnGameThread(), 0.f, 1.3f) : 0.f;
    Wall.Work = UE::Tasks::Launch(UE_SOURCE_LOCATION, [Into = Wall.Made, On = Wall.On, Off, bApart = !bOnWall, Top = Wall.Top, Plane = Wall.Plane, Line, Much]
    {
        // The bills were there first, and none of them hangs elsewhere for what grows over them. The large paintings stay in sight, and of a bill all but its upper edge.
        const FPalmWallPlan Is = FPalmWallPlan::Of(On);
        TArray<FPalmVine> Vines;
        if (Much > 0.f)
        {
            TArray<FPalmWallBox> Clear = Is.Large;
            for (const FPalmWallBox& Each : Is.Sheets) if (Each.R1 - Each.R0 > 50.f) Clear.Add({FMath::Lerp(Each.R0, Each.R1, .15f), Each.U0, FMath::Lerp(Each.R0, Each.R1, .85f), FMath::Lerp(Each.U0, Each.U1, .62f)});
            Vines = FPalmVine::Of(On, Top, Line, Much, Clear);
        }
        TArray<FPalmVine::FCorner> Corners;
        for (const FPalmVine& Each : Vines) Each.Grow(Corners, On, Top);
        Into->Vines = Cast(Corners, Plane);
        Into->Mounds = Vines.Num();
        Into->Faults = Is.Faults(On);
        Into->Bills = Is.Bills + Is.Flyers;
        Into->Paints = Is.Pieces + Is.Tags;
        Into->Rest = Is.Patches + Is.Drips + Is.Ghosts + Is.Feet;
        Into->Coats = Is.Coats;
        Into->Cracks = Is.Cracks;
        Into->Dust = Is.Dust;
        Into->Litter = Is.Litter;
        Into->Skipped = Is.Left;
        Into->Sheets = Is.Sheets;
        Into->Sheets.Append(Is.Paints);
        FPalmModel Flat, Loose;
        Cast(Flat, Is.Flat, Off, FPalmModel::Solid, bApart);
        Cast(Loose, Is.Loose, Off, FPalmModel::Cut, false);
        Cast(Loose, Is.Backs, Off, FPalmModel::Cut, false);
        Into->Flat = FPalmCast::Of(Flat);
        Into->Loose = FPalmCast::Of(Loose);
    }, UE::Tasks::ETaskPriority::BackgroundNormal);
}

UStaticMeshComponent* UPalmWalls::Put(UStaticMesh* Mesh, const FTransform& At, float Far, bool bGrown) const
{
    if (!Mesh || !IsValid(Holder)) return nullptr;
    UStaticMeshComponent* const Part = NewObject<UStaticMeshComponent>(Holder, NAME_None, RF_Transient);
    Holder->AddInstanceComponent(Part);
    Part->SetMobility(EComponentMobility::Movable);
    Part->SetStaticMesh(Mesh);
    Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Part->SetGenerateOverlapEvents(false);
    Part->SetCanEverAffectNavigation(false);
    Part->SetCastShadow(bGrown);
    if (bGrown)
    {
        Part->SetWorldPositionOffsetDisableDistance(6000);
        Part->ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Static;     // the wind in it does not draw its shadow anew
    }
    Part->SetReceivesDecals(false);
    Part->SetVisibleInRayTracing(false);
    Part->bAffectDistanceFieldLighting = false;
    Part->bAffectDynamicIndirectLighting = false;
    Part->SetTranslucentSortPriority(4);
    Part->SetupAttachment(Holder->GetRootComponent());
    Part->SetRelativeTransform(At);
    Part->SetCullDistance(Far);
    Part->RegisterComponent();
    return Part;
}

void UPalmWalls::Taste()
{
    const APlayerController* const PC = Black.bNow ? GetWorld()->GetFirstPlayerController() : nullptr;
    if (!PC || !PC->PlayerCameraManager)
    {
        if (Crumb.IsValid()) Crumb->DestroyComponent();
        Crumb.Reset();
        return;
    }
    const FRotator Way = PC->PlayerCameraManager->GetCameraRotation();
    const FTransform At(FRotator(0., Way.Yaw + 180., 0.), PC->PlayerCameraManager->GetCameraLocation() + Way.Vector() * 120.);
    if (Crumb.IsValid()) { Crumb->SetRelativeTransform(At); return; }
    FPalmModel Model;
    for (const int32 Slot : {int32(FPalmModel::Solid), int32(FPalmModel::Cut), int32(FPalmModel::Lamp)})
    {
        const double R = Slot * 3.;
        Model.Quad(FVector(R, 1., 0.), FVector(R + 1., 1., 0.), FVector(R + 1., 0., 0.), FVector(R, 0., 0.), FVector2f(.05f, .05f), FVector2f(.06f, .06f), Slot);
    }
    Crumb = Put(FPalmCast::Of(Model).Mesh(Holder, {Paints[0].Get(), Paints[1].Get(), Blooms.Num() ? Blooms[0].Get() : Paints[1].Get()}), At, 100000.f, true);
}

UMaterialInstanceDynamic* UPalmWalls::Soft(double Time)
{
    if (Coming.Num() && Time - Coming.Last().From < .25) return Softs.Last();
    UMaterialInstanceDynamic* const Made = UMaterialInstanceDynamic::Create(Base[0], this);
    if (!Made) return Paints[0];
    Made->CopyParameterOverrides(Paints[0]);
    Made->SetScalarParameterValue(TEXT("Strength"), 0.f);
    Softs.Add(Made);
    Coming.AddDefaulted_GetRef().From = Time;
    return Made;
}

void UPalmWalls::Come(double Time)
{
    // The latest are at the end, and before one that is there all are.
    for (int32 I = Coming.Num() - 1; I >= 0 && !Coming[I].bThere; --I)
    {
        const float Part = FMath::Clamp(float(Time - Coming[I].From - .25) / .8f, 0.f, 1.f);
        if (Part <= 0.f) continue;
        Softs[I]->SetScalarParameterValue(TEXT("Strength"), Part * Part * (3.f - 2.f * Part));
        if (Coming[I].Bloom != INDEX_NONE) Blooms[Coming[I].Bloom]->SetScalarParameterValue(TEXT("Grown"), Part);
        if (Part < 1.f) continue;
        Coming[I].bThere = true;
        for (const TWeakObjectPtr<UStaticMeshComponent>& Each : Coming[I].Later) if (Each.IsValid()) Each->SetVisibility(true);
        Coming[I].Later.Empty();
    }
}

bool UPalmWalls::IsWatched(const FWall& Wall) const
{
    // Nobody sees it come behind the black picture, nor far away; and what lies on the ground is thin from there.
    const APlayerController* const PC = bOnWall && !Black.bNow ? GetWorld()->GetFirstPlayerController() : nullptr;
    return PC && PC->PlayerCameraManager && Away(Wall.At, Wall.On.Long, PC->PlayerCameraManager->GetCameraLocation()) < FMath::Square(Wall.bOpen ? 7000. : 22000.);
}

void UPalmWalls::Hang(FWall& Wall)
{
    const double From = FPlatformTime::Seconds();
    FMade& Made = *Wall.Made;
    // Cell sampling can miss a shallow recess between rays. Test the actual
    // paper corners before handing the mesh to the renderer. Re-plan only this
    // wall, with unsupported areas reserved, and cap work on rough facades.
    if (!Wall.bOpen && !Wall.bGarden && !Wall.bShutter && Made.Refits < 2 && Wall.Of.IsValid())
    {
        const int32 BeforeCount = Wall.On.Not.Num();
        for (const FPalmWallBox& Box : Made.Sheets)
        {
            for (const FVector2f Point : {FVector2f(.5f,.5f), FVector2f(.06f,.06f), FVector2f(.94f,.06f), FVector2f(.06f,.94f), FVector2f(.94f,.94f)})
            {
                FDepth Met;
                const float R = FMath::Lerp(Box.R0, Box.R1, Point.X), U = FMath::Lerp(Box.U0, Box.U1, Point.Y);
                const EHit Hit = Ask(Wall, R, U, Wall.Plane + Before, Wall.Plane - 14.f, Met);
                if (Hit != EHit::Air && Met.Out >= Wall.Plane - 1.f) continue;
                Wall.On.Not.Add({R - 12.f, U - 12.f, R + 12.f, U + 12.f});
            }
        }
        if (Wall.On.Not.Num() != BeforeCount)
        {
            const int32 Attempt = Made.Refits + 1;
            Plan(Wall);
            Wall.Made->Refits = Attempt;
            return;
        }
    }
    UMaterialInstanceDynamic* const Paint = !bOnWall ? Paints[1].Get() : IsWatched(Wall) ? Soft(From) : Paints[0].Get();
    Wall.Flat = Put(Made.Flat.Mesh(Holder, {Paint}), Wall.At, Wall.bOpen ? 16000.f : Wall.bAlley ? 20000.f : Wall.bBack ? 30000.f : Wall.bGarden ? 45000.f : 12000.f);
    if (Paints[1]) Wall.Loose = Put(Made.Loose.Mesh(Holder, {nullptr, Paints[1].Get()}), Wall.At, 3500.f);
    if (Wall.Loose.IsValid() && Paint != Paints[0] && Paint != Paints[1])
    {
        Wall.Loose->SetVisibility(false);
        Coming.Last().Later.Add(Wall.Loose);
    }
    Wall.Tris = Made.Flat.Tris + Made.Loose.Tris + Made.Vines.Tris;
    Wall.Mounds = Made.Mounds;
    Wall.Bills = Made.Bills;
    Wall.Paints = Made.Paints;
    Wall.Rest = Made.Rest;
    Wall.Skipped = Made.Skipped;
    Wall.Coats = Made.Coats;
    Wall.Cracks = Made.Cracks;
    Wall.Dust = Made.Dust;
    Wall.Litter = Made.Litter;
    Wall.Faults = Made.Faults;
    Wall.Sheets = MoveTemp(Made.Sheets);
    if (Made.Vines.Tris == 0) Wall.Made.Reset();
    Wall.Work = UE::Tasks::FTask();
    Wall.Is = FWall::Hung;
    Slowest = FMath::Max(Slowest, FPlatformTime::Seconds() - From);
    PalmCity::Did(TEXT("wall bills"));
}

void UPalmWalls::Grow(FWall& Wall)
{
    const double From = FPlatformTime::Seconds();
    const TSharedPtr<FMade, ESPMode::ThreadSafe> Made = Wall.Made;
    Wall.Made.Reset();
    if (!Made || Blooms.Num() == 0) return;
    // What he sees coming comes flower by flower.
    FSoft* const Group = IsWatched(Wall) && Soft(From) != Paints[0] ? &Coming.Last() : nullptr;
    if (Group && bGrows && Group->Bloom == INDEX_NONE)
        if (UMaterialInstanceDynamic* const Bloom = UMaterialInstanceDynamic::Create(Leaf, this))
        {
            Bloom->CopyParameterOverrides(Blooms[0]);
            Bloom->SetScalarParameterValue(TEXT("Grown"), 0.f);
            Group->Bloom = Blooms.Add(Bloom);
        }
    Wall.Vines = Put(Made->Vines.Mesh(Holder, {Blooms[Group && Group->Bloom != INDEX_NONE ? Group->Bloom : 0].Get()}), Wall.At, 45000.f, true);
    if (Group && Group->Bloom == INDEX_NONE && Wall.Vines.IsValid())
    {
        Wall.Vines->SetVisibility(false);
        Group->Later.Add(Wall.Vines);
    }
    Slowest = FMath::Max(Slowest, FPlatformTime::Seconds() - From);
    PalmCity::Did(TEXT("wall flowers"));
}

int32 UPalmWalls::Nearest(const FVector& Eye, bool bFar, bool bStreets) const
{
    // The garden walls are few and long: all of them while there is time for it. Their backs come after what is twice as far, and not before others have built what lies there.
    // The other pavements ask for many rays: they come after a wall six times as far, or whoever drives fast for the first time would get to bare walls. When no wall is waiting
    // they are measured wherever they are, so that later he finds them done.
    const double Time = FPlatformTime::Seconds();
    int32 Best = INDEX_NONE;
    double Least = 1.e30;
    for (int32 I = 0; I < Walls.Num(); ++I)
    {
        const FWall& Wall = Walls[I];
        if (Wall.Is != FWall::Fresh || Time < Wall.Later || (Wall.bOpen && !bStreets)) continue;
        const double Off = Away(Wall.At, Wall.On.Long, Eye) * (Wall.bBack ? 4. : Wall.bOpen ? 36. : 1.);
        if (Off < Least && (Wall.bGarden || Wall.bOpen || bStand) && (Off < Reach * Reach || Wall.bOpen || (bFar && Wall.bGarden && !Wall.bBack))) { Least = Off; Best = I; }
    }
    return Best;
}

void UPalmWalls::Report()
{
    // A street is all the walls in one line.
    struct FStreet { FName Name; int32 Walls = 0, Bills = 0, Paints = 0, Rest = 0, Skipped = 0, Bare = 0, Shut = 0, Coats = 0, Cracks = 0, Gaps = 0, Dust = 0, Litter = 0, Mounds = 0, Caps = 0; double Metres = 0.; };
    TArray<FStreet> Streets;
    FIntVector Faults = FIntVector::ZeroValue;
    FStreet Sum;
    int32 Tris = 0, Fresh = 0, Blind = 0, Alley = 0, Backs = 0, Shutters = 0, Open = 0, Strewn = 0;
    for (const FWall& Wall : Walls)
    {
        if (Wall.bOpen) { Open += Wall.Is == FWall::Hung ? 1 : 0; Strewn += Wall.Litter; Tris += Wall.Tris; continue; }
        if (Wall.Is == FWall::Fresh) { ++Fresh; continue; }
        Alley += Wall.bAlley && Wall.Is == FWall::Hung ? 1 : 0;
        Backs += Wall.bBack && Wall.Is == FWall::Hung ? 1 : 0;
        Shutters += Wall.bShutter && Wall.Is == FWall::Hung ? 1 : 0;
        Blind += Wall.bBlind ? 1 : 0;
        const FVector At = Wall.At.GetLocation(), Out = Wall.At.GetUnitAxis(EAxis::X);
        const bool bX = FMath::Abs(Out.X) > .7;
        const FName Name(*FString::Printf(TEXT("%s_%s%d"), Wall.bBack ? TEXT("back") : Wall.bGarden ? TEXT("garden") : TEXT("house"), bX ? TEXT("x") : TEXT("y"), FMath::RoundToInt32((bX ? At.X : At.Y) / 1000.)));
        FStreet* Street = Streets.FindByPredicate([Name](const FStreet& S) { return S.Name == Name; });
        if (!Street) { Street = &Streets.AddDefaulted_GetRef(); Street->Name = Name; }
        for (FStreet* const To : {Street, &Sum})
        {
            To->Shut += Wall.Shut + Wall.Air;
            if (Wall.Is == FWall::Bare) { ++To->Bare; continue; }
            ++To->Walls; To->Bills += Wall.Bills; To->Paints += Wall.Paints; To->Rest += Wall.Rest; To->Skipped += Wall.Skipped; To->Metres += Wall.On.Long * .01;
            To->Coats += Wall.Coats; To->Cracks += Wall.Cracks; To->Gaps += Wall.On.Gaps.Num(); To->Caps += Wall.On.Caps.Num();
            To->Dust += Wall.Dust; To->Litter += Wall.Litter; To->Mounds += Wall.Mounds;
        }
        Faults += Wall.Faults;
        Tris += Wall.Tris;
    }
    Streets.Sort([](const FStreet& A, const FStreet& B) { return A.Bills + A.Paints > B.Bills + B.Paints; });
    for (int32 I = 0; I < FMath::Min(12, Streets.Num()); ++I)
    {
        const FStreet& S = Streets[I];
        if (S.Walls) UE_LOG(LogTemp, Display, TEXT("PALM_WALLS street=%s walls=%d metres=%.0f bills=%d graffiti=%d dirt=%d no_room=%d taken_cells=%d bare=%d"), *S.Name.ToString(), S.Walls, S.Metres, S.Bills, S.Paints, S.Rest, S.Skipped, S.Shut, S.Bare);
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_WALLS done walls=%d alley=%d shutters=%d backs=%d metres=%.0f coats=%d cracks=%d gaps=%d caps=%d dust=%d litter=%d streets=%d strewn=%d vines=%d softly=%d bills=%d graffiti=%d dirt=%d no_room=%d bare=%d blind=%d later=%d screwed_on=%d tris=%d rays=%d survey_ms=%.1f slowest_mesh_ms=%.2f too_deep=%d on_windows=%d past_the_end=%d"),
        Sum.Walls, Alley, Shutters, Backs, Sum.Metres, Sum.Coats, Sum.Cracks, Sum.Gaps, Sum.Caps, Sum.Dust, Sum.Litter, Open, Strewn, Sum.Mounds, Softs.Num(), Sum.Bills, Sum.Paints, Sum.Rest, Sum.Skipped, Sum.Bare, Blind, Fresh, FPalmWallBusy::In(GetWorld()).Num(), Tris, Rays, Seconds * 1000., Slowest * 1000., Faults.X, Faults.Y, Faults.Z);
}

void UPalmWalls::Check()
{
    int32 Sheets = 0, Air = 0, Covered = 0, Gone = 0, Spots = 0, Loose = 0, Steps = 0, Sunk = 0, High = 0, Strides = 0, Deep = 0, Tall = 0, Treads = 0, Low = 0, Lofty = 0;
    FIntVector Faults = FIntVector::ZeroValue;
    for (const FWall& Wall : Walls)
    {
        if (Wall.Is != FWall::Hung) continue;
        Faults += Wall.Faults;
        // A pavement in the middle of each of its squares.
        const FPalmWallField& Field = Wall.On.Field;
        for (int32 K = 0; Wall.bOpen && K + Field.Across + 1 < Field.High.Num(); ++K)
        {
            float Up = 0.f;
            const float Its[4] = {Field.High[K], Field.High[K + 1], Field.High[K + Field.Across], Field.High[K + Field.Across + 1]};
            if (K % Field.Across == Field.Across - 1 || FMath::Min(FMath::Min(Its[0], Its[1]), FMath::Min(Its[2], Its[3])) <= FPalmWallStretch::Nowhere) continue;
            if (!Below(Wall, Field.R0 + (K % Field.Across + .5f) * Field.Stride, Field.Out0 + (K / Field.Across + .5f) * Field.Stride, Up)) continue;
            const float Off = (Its[0] + Its[1] + Its[2] + Its[3]) * .25f - Up;
            ++Treads;
            Low += Off < -.7f ? 1 : 0;
            Lofty += Off > 1.5f ? 1 : 0;
        }
        if (Wall.bOpen) continue;
        if (!Wall.Of.IsValid() || !Wall.Of->IsVisible()) { Gone += Wall.Sheets.Num(); continue; }
        for (const FPalmWallBox& Box : Wall.Sheets)
        {
            ++Sheets;
            bool bAir = false, bCovered = false;
            for (const FVector2f& Part : {FVector2f(.5f, .5f), FVector2f(.06f, .06f), FVector2f(.94f, .06f), FVector2f(.06f, .94f), FVector2f(.94f, .94f)})
            {
                FDepth Met;
                const EHit Hit = Ask(Wall, FMath::Lerp(Box.R0, Box.R1, Part.X), FMath::Lerp(Box.U0, Box.U1, Part.Y), Wall.Plane + Before, Wall.Plane - 14.f, Met);
                bAir |= Hit == EHit::Air || Met.Out < Wall.Plane - (Wall.bShutter ? 2.f * Folds : 1.f);
                bCovered |= Hit == EHit::Other && Met.Out > Wall.Plane + 1.f;
            }
            Air += bAir ? 1 : 0;
            Covered += bCovered ? 1 : 0;
            if (bAir && Air < 4) UE_LOG(LogTemp, Display, TEXT("PALM_WALLS check in the air at=%s wide=%.0f high=%.0f garden=%d"), *Wall.At.TransformPosition(FVector(Wall.Plane, -(Box.R0 + Box.R1) * .5f, (Box.U0 + Box.U1) * .5f)).ToCompactString(), Box.R1 - Box.R0, Box.U1 - Box.U0, Wall.bGarden ? 1 : 0);
        }
        // And whether there is a wall behind the coats, up to their upper edge.
        for (float R = 15.f; Wall.Coats > 0 && R < Wall.On.Long; R += 55.f)
            for (const float U : {14.f, Wall.On.High * .5f, Wall.On.High - 3.f})
            {
                if (Wall.On.Gaps.ContainsByPredicate([R, U](const FPalmWallBox& Gap) { return R > Gap.R0 && R < Gap.R1 && U > Gap.U0 && U < Gap.U1; })) continue;
                FDepth Met;
                const EHit Hit = Ask(Wall, R, U, Wall.Plane + Before, Wall.Plane - 14.f, Met);
                ++Spots;
                Loose += Hit == EHit::Air || Met.Out < Wall.Plane - 1.f ? 1 : 0;
            }
        // The pavement half way between two places that were measured: what lies there should neither sink in nor stand off.
        for (int32 I = 0; I + 1 < Wall.On.Ground.Num(); ++I)
        {
            const FVector2f A = Wall.On.Ground[I], B = Wall.On.Ground[I + 1];
            if (A.X <= FPalmWallStretch::Nowhere || B.X <= FPalmWallStretch::Nowhere) continue;
            for (const float Out : {20.f, 90.f})
            {
                float Up = 0.f;
                if (!Below(Wall, Wall.On.Long * (I + .5f) / (Wall.On.Ground.Num() - 1), Out, Up)) continue;
                const float Off = FMath::Lerp((A.X + B.X) * .5f, (A.Y + B.Y) * .5f, Out / FPalmWallStretch::Reach) - Up;
                ++Steps;
                Sunk += Off < -.7f ? 1 : 0;
                High += Off > 1.5f ? 1 : 0;
            }
        }
        // And farther out, half a stride beyond every row.
        const TArray<float>& Walk = Wall.On.Walk;
        for (int32 K = 0, Many = Wall.On.Ground.Num(); K + Many < Walk.Num(); ++K)
        {
            float Up = 0.f;
            if (Walk[K] <= FPalmWallStretch::Nowhere || Walk[K + Many] <= FPalmWallStretch::Nowhere) continue;
            if (!Below(Wall, FMath::Clamp(Wall.On.Long * (K % Many) / (Many - 1), 3.f, Wall.On.Long - 3.f), FPalmWallStretch::Reach + (K / Many + 1.5f) * FPalmWallStretch::Stride, Up)) continue;
            const float Off = (Walk[K] + Walk[K + Many]) * .5f - Up;
            ++Strides;
            Deep += Off < -.7f ? 1 : 0;
            Tall += Off > 1.5f ? 1 : 0;
        }
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_WALLS check sheets=%d too_deep=%d on_windows=%d past_the_end=%d in_the_air=%d behind_something=%d wall_gone=%d coat_spots=%d coat_in_the_air=%d ground_spots=%d ground_sunk=%d ground_high=%d walk_spots=%d walk_sunk=%d walk_high=%d street_spots=%d street_sunk=%d street_high=%d"), Sheets, Faults.X, Faults.Y, Faults.Z, Air, Covered, Gone, Spots, Loose, Steps, Sunk, High, Strides, Deep, Tall, Treads, Low, Lofty);
}

void UPalmWalls::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UWorld* const World = GetWorld();
    if (!World || !World->HasBegunPlay() || bFailed || !PalmMap::Of(World).bLanes) return;
    const double Time = FPlatformTime::Seconds();
    if (!CVarWalls.GetValueOnGameThread())
    {
        // Out of sight at once; what it takes is given back when it stays off.
        if (Stage == EStage::Waits) return;
        if (!bHidden)
        {
            bHidden = true;
            OffAt = Time;
            if (IsValid(Holder)) Holder->SetActorHiddenInGame(true);
            UE_LOG(LogTemp, Display, TEXT("PALM_WALLS on=0"));
        }
        else if (Time - OffAt > 20.) Clear();
        return;
    }
    if (bHidden)
    {
        bHidden = false;
        if (IsValid(Holder)) Holder->SetActorHiddenInGame(false);
        UE_LOG(LogTemp, Display, TEXT("PALM_WALLS on=1"));
    }
    const bool bMay = Black.Look(World);
    if (Stage != EStage::Waits && !IsValid(Holder)) { Clear(); return; }
    switch (Stage)
    {
    case EStage::Waits:
        if (bMay && Start()) Stage = EStage::Reads;
        return;
    case EStage::Reads:
        if (!Work.IsCompleted()) return;
        if (Art->bKept) Stage = EStage::Dyes;
        else if (bMay && Draw()) Stage = EStage::Paints;
        return;
    case EStage::Paints:
        if (Work.IsCompleted()) Stage = EStage::Dyes;
        return;
    case EStage::Dyes:
        if (!bMay || !Dye()) return;
        if (bFailed) { Clear(); return; }
        Stage = EStage::Hangs;
        return;
    default:
        break;
    }

    if (Time > SoakAt) { SoakAt = Time + .3; Soak(); }
    Come(Time);
    if (Black.bNow || Crumb.IsValid()) Taste();
    // The houses when the map has come in; the garden walls stand up when the picture opens.
    if (!bHouses && Black.bGround && bMay) { FindHouses(); return; }
    if (OpenAt <= 0. && !Black.bNow) OpenAt = Time;
    const bool bSoon = OpenAt <= 0. || Time - OpenAt < 45.;
    if (!bGarden && OpenAt > 0. && Time > GardenAt)
    {
        GardenAt = Time + (bSoon ? .4 : 3.);
        if (FindGarden()) { bGarden = true; RushTill = Time + 6.; if (bMurals) Murals(); }
        return;
    }
    if (bGarden && bOnWall && Time > StreetsAt && CVarWallsStreets.GetValueOnGameThread() && CVarWallsGround.GetValueOnGameThread())
    {
        StreetsAt = Time + (bSoon ? 2. : 5.);
        FindStreets();
    }
    Watch(Time);
    // What has been taken down takes its bills with it, and what is there instead is asked anew. Some in each frame: there are more than a thousand, and one by one a round took nearly half a minute.
    for (int32 K = FMath::Min(4, Walls.Num()); K > 0; --K)
    {
        Turn = (Turn + 1) % Walls.Num();
        FWall& Wall = Walls[Turn];
        if (Wall.Is == FWall::Hung && !Wall.bOpen && (!Stands(Wall.Of) || Wall.Parts.ContainsByPredicate([](const TWeakObjectPtr<UPrimitiveComponent>& Part) { return !Stands(Part); }))) { Renew(Wall); StandAt = 0.; }
    }

    // In the first seconds after the black picture, and behind every later one, as fast as it goes; else hardly anything of a frame.
    const bool bRush = Time < RushTill || Black.bNow;
    const bool bLate = PalmCity::Now(World).Late > .2f;
    for (int32 I = Planned.Num() - 1; I >= 0; --I)
    {
        FWall& Wall = Walls[Planned[I]];
        if (!Wall.Work.IsCompleted() || (!bMay && !bRush)) continue;
        if (!bRush && Time < HangAt) break;
        if (Wall.Is == FWall::Hung) Grow(Wall);
        else Hang(Wall);
        if (!Wall.Made) Planned.RemoveAt(I);
        HangAt = Time + (bLate ? .35 : .18);
        break;
    }
    if (Planned.Num() >= 6) return;
    const APlayerController* const PC = World->GetFirstPlayerController();
    if (!PC || !PC->PlayerCameraManager) return;
    const double Until = Time + (Black.bNow ? .008 : bRush ? .0018 : bLate ? .00006 : .0001);
    // Before the garden walls have come there is no telling which houses are behind them.
    if (!bGarden && bSoon) return;
    if (bMurals && !bDealt) Murals();
    if (Now == INDEX_NONE)
    {
        if (Time < SeekAt) return;
        const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
        Now = Nearest(Eye, bRush);
        // The news is about the walls: it does not wait for the last pavement.
        const auto IsWall = [this](int32 I) { return !Walls[I].bOpen; };
        if (Time > TellAt && (Now == INDEX_NONE || (!IsWall(Now) && Nearest(Eye, bRush, false) == INDEX_NONE)) && !Planned.ContainsByPredicate(IsWall))
        {
            int32 Hung = 0;
            for (const FWall& Wall : Walls) Hung += Wall.Is == FWall::Hung || Wall.Is == FWall::Bare ? 1 : 0;
            if (Hung != Seen) { Seen = Hung; TellAt = Time + 30.; Report(); }
        }
        if (Now == INDEX_NONE) { SeekAt = Time + .5; return; }
    }
    FWall& Wall = Walls[Now];
    const bool bDone = Look(Wall, Until);
    Seconds += FPlatformTime::Seconds() - Time;
    if (!bDone) return;
    if (Wall.Is != FWall::Bare) { Plan(Wall); Planned.Add(Now); }
    else if (Wall.Later > Time) Renew(Wall);
    Now = INDEX_NONE;
}
