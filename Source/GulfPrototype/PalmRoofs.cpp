#include "PalmRoofs.h"

#include "PalmBrush.h"
#include "PalmCityState.h"
#include "PalmHouseModel.h"
#include "PalmHousePlan.h"
#include "PalmHouseWear.h"
#include "PalmMap.h"
#include "PalmPaper.h"
#include "PalmWestEnd.h"
#include "Camera/PlayerCameraManager.h"
#include "Chaos/TriangleMeshImplicitObject.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Level.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MeshDescription.h"
#include "PhysicsEngine/BodySetup.h"
#include "UObject/UObjectIterator.h"
#include "PalmMapBeach_Lanes.inl"

namespace
{
TAutoConsoleVariable<int32> CVarRoofs(TEXT("palm.Roofs"), 1,
    TEXT("1 = the houses of the back streets have colours, window frames, balconies, eaves, more storeys, towers at the corners and things on their roofs, no two neighbours alike. 0 = the white boxes of the map."));
TAutoConsoleVariable<int32> CVarRoofsColour(TEXT("palm.Roofs.Colour"), 1, TEXT("1 = their walls are painted, too. 0 = they stay white behind the new parts."));
TAutoConsoleVariable<float> CVarRoofsAge(TEXT("palm.Roofs.Age"), 1.25f, TEXT("How much rain, dust and sun have left on their walls. 0 = freshly painted."));
TAutoConsoleVariable<float> CVarRoofsFar(TEXT("palm.Roofs.Far"), 13000.f, TEXT("How far their frames, rails and plants are drawn, in cm."));

struct FPaneRow { const TCHAR* Mesh; float X, Y, Z, Yaw, Wide, High; int32 Kind; };
const FPaneRow Panes[] = {
#define PALM_FAR_WINDOW(Mesh, X, Y, Z, Yaw, Wide, High, Kind) {TEXT(Mesh), X, Y, Z, Yaw, Wide, High, Kind},
#include "PalmMapBeach_Far.inl"
    {nullptr, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0}};
constexpr int32 PaneCount = UE_ARRAY_COUNT(Panes) - 1;
// So many houses are added behind the streets.
constexpr int32 AddedCount = 0
#define PALM_FAR_HOUSE(Mesh, X, Y, Z, Yaw, Size) + 1
#include "PalmMapBeach_Far.inl"
    ;

const TCHAR* const NewPaint = TEXT("/Game/PalmDetail/M_PalmHouse.M_PalmHouse");
const TCHAR* const WallPaint = TEXT("/Game/PalmDetail/M_PalmHouseWall.M_PalmHouseWall");
const TCHAR* const OldPaint = TEXT("/Game/PalmHeat/World/Materials/M_Palm_Solid.M_Palm_Solid");
const FName Albedo(TEXT("Albedo Color"));
// Lime wash in the sun is no brighter than that, however white it looks; and how bright the walls of the map are before they are dyed.
constexpr float Lime = .78f;
const FLinearColor Bare0(.600f, .575f, .540f);
constexpr int32 Ahead = 10, SharesInTheDark = 3, ActorsAStep = 2500, GrainSide = 512;
constexpr int32 AtOnce = 15000;         // so many triangles become a mesh in one step, at the most
constexpr double ByARoad = 7000.;       // an added house whose middle is further off stays as it is

// 0 by day, 1 when it is night enough for lamps.
float NightOf(const UWorld* World)
{
    return UPalmMapStage::DayRaised(World) ? 0.f : FMath::GetMappedRangeValueClamped(FVector2f(.15f, .6f), FVector2f(0.f, 1.f), PalmCity::Dark(World));
}

// What the picture on a wall is multiplied with, so that it has the colour of that scheme.
FLinearColor Stain(int32 Scheme, float Alpha)
{
    const FLinearColor Wall(PalmHouseInk::Seen(Scheme * PalmHouseInk::PerScheme + PalmHouseInk::Wall).QuantizeRound());
    return FLinearColor(Wall.R * Lime / Bare0.R, Wall.G * Lime / Bare0.G, Wall.B * Lime / Bare0.B, Alpha);
}

// Smooth noise that meets itself at the edge of the picture, 0 to 1.
float Cloud(float X, float Y, int32 Cells, uint32 Seed)
{
    const float U = X * Cells, V = Y * Cells;
    const int32 I = FMath::FloorToInt32(U), J = FMath::FloorToInt32(V);
    const float A = FMath::SmoothStep(0.f, 1.f, U - I), B = FMath::SmoothStep(0.f, 1.f, V - J);
    const auto At = [Cells, Seed](int32 P, int32 Q)
    {
        uint32 H = uint32((P % Cells + Cells) % Cells) * 374761393u + uint32((Q % Cells + Cells) % Cells) * 668265263u + Seed * 2246822519u;
        H = (H ^ (H >> 13)) * 1274126177u;
        return float((H ^ (H >> 16)) & 0xffff) / 65535.f;
    };
    return FMath::Lerp(FMath::Lerp(At(I, J), At(I + 1, J), A), FMath::Lerp(At(I, J + 1), At(I + 1, J + 1), A), B);
}

// Two metres of plaster: red and green how it is bent, blue how light it is, alpha where the rain runs down. And all smaller copies.
TArray<TArray<FColor>> Grain()
{
    TArray<float> High;
    High.SetNumUninitialized(GrainSide * GrainSide);
    for (int32 Y = 0; Y < GrainSide; ++Y)
        for (int32 X = 0; X < GrainSide; ++X)
        {
            const float U = float(X) / GrainSide, V = float(Y) / GrainSide;
            // Grit, the strokes of the trowel, and a few pits.
            High[Y * GrainSide + X] = Cloud(U, V, 170, 3) * .55f + Cloud(U, V, 64, 5) * .8f + Cloud(U, V, 18, 7) * 1.5f + Cloud(U, V, 6, 11) * 1.6f - FMath::Max(0.f, Cloud(U, V, 40, 13) - .86f) * 9.f;
        }
    TArray<TArray<FColor>> Copies;
    TArray<FColor>& Whole = Copies.AddDefaulted_GetRef();
    Whole.SetNumUninitialized(GrainSide * GrainSide);
    constexpr int32 Wrap = GrainSide - 1;
    for (int32 Y = 0; Y < GrainSide; ++Y)
        for (int32 X = 0; X < GrainSide; ++X)
        {
            const float U = float(X) / GrainSide, V = float(Y) / GrainSide;
            const float Dx = High[Y * GrainSide + ((X + 1) & Wrap)] - High[Y * GrainSide + ((X - 1) & Wrap)], Dy = High[((Y + 1) & Wrap) * GrainSide + X] - High[((Y - 1) & Wrap) * GrainSide + X];
            const float Tone = Cloud(U, V, 5, 17) * .45f + Cloud(U, V, 13, 19) * .3f + Cloud(U, V, 90, 23) * .25f, Run = Cloud(U, V, 11, 29) * .6f + Cloud(U, V, 34, 31) * .4f;
            const auto Byte = [](float F) { return uint8(FMath::Clamp(FMath::RoundToInt32(F * 255.f), 0, 255)); };
            Whole[Y * GrainSide + X] = FColor(Byte(.5f - Dx * .42f), Byte(.5f - Dy * .42f), Byte(.5f + (Tone - .5f) * 1.5f), Byte(Run));
        }
    for (int32 Side = GrainSide / 2; Side > 0; Side /= 2)
    {
        const TArray<FColor> From = Copies.Last();
        TArray<FColor>& To = Copies.AddDefaulted_GetRef();
        To.SetNumUninitialized(Side * Side);
        for (int32 Y = 0; Y < Side; ++Y)
            for (int32 X = 0; X < Side; ++X)
            {
                const FColor &A = From[Y * 2 * Side * 2 + X * 2], &B = From[Y * 2 * Side * 2 + X * 2 + 1], &C = From[(Y * 2 + 1) * Side * 2 + X * 2], &D = From[(Y * 2 + 1) * Side * 2 + X * 2 + 1];
                To[Y * Side + X] = FColor(uint8((A.R + B.R + C.R + D.R + 2) / 4), uint8((A.G + B.G + C.G + D.G + 2) / 4), uint8((A.B + B.B + C.B + D.B + 2) / 4), uint8((A.A + B.A + C.A + D.A + 2) / 4));
            }
    }
    return Copies;
}

// The triangles the walls stop a bullet with. Whether UPalmHouses has asked for them already or not, they are there afterwards.
bool Shape(UStaticMesh& Mesh, TArray<FVector3f>& Points, TArray<int32>& Tris)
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
        const int32 First = Points.Num();
        for (uint32 I = 0; I < Each->Particles().Size(); ++I) { const auto& P = Each->Particles().GetX(int32(I)); Points.Add(FVector3f(float(P[0]), float(P[1]), float(P[2]))); }
        const auto Take = [&Tris, First](const auto& All) { for (const auto& T : All) for (int32 K = 0; K < 3; ++K) Tris.Add(First + int32(T[K])); };
        if (Each->Elements().RequiresLargeIndices()) Take(Each->Elements().GetLargeIndexBuffer()); else Take(Each->Elements().GetSmallIndexBuffer());
    }
    return Tris.Num() >= 12;
}
}

struct UPalmRoofs::FStock
{
    struct FShop { FVector At = FVector::ZeroVector, Out = FVector::ZeroVector, Sign = FVector::ZeroVector; bool bSign = false; };
    struct FMade
    {
        FPalmHouseCast Big;
        TArray<FPalmHouseCast> Fine;
        TArray<FBox> Solids;
        TArray<FPalmHouseDress::FBoard> Boards;
    };
    // Given on the way there.
    TArray<TArray<FVector3f>> Points;       // by kind
    TArray<TArray<int32>> Tris;
    TArray<TArray<FPalmHousePane>> Rows;
    TArray<FPalmHouseSite> Sites;
    TArray<FPalmHouseRoad> Roads;
    TArray<FShop> Shops;
    bool bSquares = false, bGround = false, bPlaster = false;
    int32 Added = 0;                        // from that one on they are added ones: nobody else makes their ground floors
    // Brought back.
    TArray<FPalmHouseShape> Shapes;
    TArray<FPalmHouseOrder> Orders;
    TArray<FMade> Made;                     // by house; each is written by the one job of that house
    TArray<TArray<FColor>> Grain, Wear;
    int32 Keeps = 0, WearRows = 1;
    double Took = 0.;

    void Plan()
    {
        const double From = FPlatformTime::Seconds();
        Shapes.SetNum(Points.Num());
        for (int32 K = 0; K < Points.Num(); ++K) if (Tris[K].Num()) Shapes[K].Read(Points[K], Tris[K], Rows[K]);
        Orders = PalmHouseTown(Shapes, Sites, Roads);
        // A shop has a wide front, an awning and a sign on that wall.
        for (int32 I = 0; I < Sites.Num(); ++I)
        {
            Orders[I].bGround = bGround || I >= Added;
            const FRotator Its(0., Sites[I].Yaw, 0.);
            for (const FShop& Shop : Shops)
            {
                if (FVector::DistSquared2D(Shop.At, Sites[I].At) > FMath::Square(7000.)) continue;
                const FVector At = Its.UnrotateVector(Shop.At - Sites[I].At), Out = Its.UnrotateVector(Shop.Out);
                for (int32 W = 0; W < Shapes[Sites[I].Shape].Walls.Num(); ++W)
                {
                    const FPalmHouseWall& Wall = Shapes[Sites[I].Shape].Walls[W];
                    const FVector D = At - Wall.Spot.Foot;
                    const double R = D | Wall.Spot.Right, O = D | Wall.Spot.Out;
                    if ((Out | Wall.Spot.Out) < .8 || FMath::Abs(O) > 170. || R < -200. || R > Wall.Wide + 200.) continue;
                    Orders[I].Keeps.Add({W, R - 345., R + 345., 560.});
                    ++Keeps;
                    if (const double Side = (Its.UnrotateVector(Shop.Sign - Sites[I].At) - Wall.Spot.Foot) | Wall.Spot.Right; Shop.bSign) Orders[I].Signs.Add({W, Side - 62., Side + 62., 745.});
                }
            }
        }
        if (!bSquares || bPlaster) Grain = ::Grain();
        if (bPlaster) Wear = PalmHouseWear::Paint(Shapes, WearRows);
        Took = FPlatformTime::Seconds() - From;
    }
    void Make(int32 I)
    {
        FPalmHouseDress Dress;
        Dress.Make(Shapes[Sites[I].Shape], Orders[I]);
        Made[I].Big = FPalmHouseCast::Of(Dress.Big, bSquares);
        if (!Orders[I].bFar) Made[I].Fine = FPalmHouseCast::Parts(Dress.Fine, bSquares, AtOnce);
        Made[I].Solids = MoveTemp(Dress.Big.Solids);
        Made[I].Boards = MoveTemp(Dress.Boards);
    }
};

void UPalmRoofs::Deinitialize()
{
    // The houses and the walls go with the world.
    Holder = nullptr;
    Dyed.Reset();
    Houses.Reset();
    Clear();
    Super::Deinitialize();
}

void UPalmRoofs::Clear()
{
    Bleach();
    for (const FHouse& House : Houses) if (House.Is.IsValid()) Swap(House, false);
    if (IsValid(Holder)) Holder->Destroy();
    Holder = nullptr;
    Skin = nullptr;
    Dyes.Reset();
    DyedFrom.Reset();
    DyeScheme.Reset();
    GrainIs = WearIs = nullptr;
    Stock.Reset();          // the background keeps its own hold on it
    Plan = UE::Tasks::FTask();
    Jobs.Reset();
    Kinds.Reset();
    Houses.Reset();
    Order.Reset();
    Fines.Reset();
    Bare.Reset();
    Stage = EStage::Waits;
    Level = Actor = Next = Asked = Turn = Waited = Big = Fine = 0;
    DarkWas = WetWas = -1.f;
    LooksAt = Seconds = 0.;
    bShown = true;
}

bool UPalmRoofs::IsDecided() const
{
    return Stage >= EStage::Builds || bFailed || CVarRoofs.GetValueOnGameThread() == 0 || CVarRoofsColour.GetValueOnGameThread() == 0;
}

int32 UPalmRoofs::SchemeOf(const UStaticMeshComponent* House) const
{
    if (!House || !bColour || !bShown || Stage < EStage::Builds) return INDEX_NONE;
    const FHouse* const Its = Houses.FindByPredicate([House](const FHouse& Each) { return Each.Is.Get() == House; });
    return Its ? Its->Scheme : INDEX_NONE;
}

bool UPalmRoofs::WallOf(const UStaticMeshComponent* House, FLinearColor& Seen) const
{
    const int32 Scheme = SchemeOf(House);
    if (Scheme == INDEX_NONE) return false;
    Seen = PalmHouseInk::Seen(Scheme * PalmHouseInk::PerScheme + PalmHouseInk::Wall);
    return true;
}

bool UPalmRoofs::Look()
{
    const TArray<ULevel*>& All = GetWorld()->GetLevels();
    for (int32 Left = ActorsAStep; Left > 0 && Level < All.Num(); --Left)
    {
        const ULevel* const Its = All[Level];
        if (!Its || !Its->bIsVisible || Actor >= Its->Actors.Num()) { ++Level; Actor = 0; continue; }
        const AStaticMeshActor* const Piece = Cast<AStaticMeshActor>(Its->Actors[Actor++]);
        UStaticMeshComponent* const Part = Piece && !Piece->IsHidden() ? Piece->GetStaticMeshComponent() : nullptr;
        const UStaticMesh* const Mesh = Part ? Part->GetStaticMesh() : nullptr;
        if (!Mesh || !Part->IsRegistered() || !Part->IsVisible()) continue;
        const int32 Kind = Kinds.IndexOfByPredicate([Name = Mesh->GetFName()](const FKind& K) { return K.Mesh == Name; });
        // Made for upright ones as large as the map has them.
        if (Kind != INDEX_NONE && Part->GetComponentScale().Equals(FVector::OneVector, .02) && Part->GetComponentQuat().GetUpVector().Z > .999)
        {
            FHouse& House = Houses.AddDefaulted_GetRef();
            House.Is = Part;
            House.Kind = Kind;
            House.At = Part->GetComponentTransform();
        }
    }
    return Level >= All.Num();
}

TArray<UInstancedStaticMeshComponent*> UPalmRoofs::Added() const
{
    TArray<UInstancedStaticMeshComponent*> All;
    for (TObjectIterator<UInstancedStaticMeshComponent> It; It; ++It)
    {
        const UStaticMesh* const Mesh = It->GetWorld() == GetWorld() && It->IsRegistered() ? It->GetStaticMesh().Get() : nullptr;
        if (Mesh && Kinds.ContainsByPredicate([Name = Mesh->GetFName()](const FKind& K) { return K.Mesh == Name; })) All.Add(*It);
    }
    return All;
}

void UPalmRoofs::Borrow()
{
    TArray<FPalmHouseRoad> Roads;
    for (const PalmMapBeach::FRoadRect& R : PalmMapBeach::RoadRects) Roads.Add({R.X, R.Y, R.yawDeg, R.halfLength, R.halfWidth});
    for (UInstancedStaticMeshComponent* const Many : Added())
    {
        const UStaticMesh& Mesh = *Many->GetStaticMesh();
        const FVector Middle = Mesh.GetBoundingBox().GetCenter();
        for (int32 I = 0; I < Many->GetInstanceCount(); ++I)
        {
            FTransform At;
            if (!Many->GetInstanceTransform(I, At, true)) continue;
            const FVector Size = At.GetScale3D();
            if (Size.X < .8 || Size.X > 1.3 || !Size.Equals(FVector(Size.X), .02) || At.GetUnitAxis(EAxis::Z).Z < .999) continue;
            const FVector Its = At.TransformPosition(Middle);
            if (!Roads.ContainsByPredicate([&Its](const FPalmHouseRoad& R) { return R.Off(Its) <= ByARoad; })) continue;
            FHouse& House = Houses.AddDefaulted_GetRef();
            House.Kind = Kinds.IndexOfByPredicate([Name = Mesh.GetFName()](const FKind& K) { return K.Mesh == Name; });
            House.At = At;
            House.Many = Many;
            House.Copy = I;
        }
    }
}

void UPalmRoofs::Swap(const FHouse& House, bool bOurs) const
{
    UInstancedStaticMeshComponent* const Many = House.Many.Get();
    if (!Many || !Many->IsValidInstance(House.Copy)) return;
    FTransform At = House.At;
    if (bOurs) At.SetScale3D(FVector(.001));
    Many->UpdateInstanceTransform(House.Copy, At, true, true, true);
}

void UPalmRoofs::Read()
{
    Stock = MakeShared<FStock, ESPMode::ThreadSafe>();
    Stock->bSquares = !bNew;
    Stock->bPlaster = Plaster != nullptr;
    // The ground floors are UPalmFrontage's where it is there and on.
    const IConsoleVariable* const Front = IConsoleManager::Get().FindConsoleVariable(TEXT("palm.Frontage"));
    Stock->bGround = !Front || Front->GetInt() == 0;
    Stock->Points.SetNum(Kinds.Num());
    Stock->Tris.SetNum(Kinds.Num());
    Stock->Rows.SetNum(Kinds.Num());
    for (int32 K = 0; K < Kinds.Num(); ++K)
    {
        for (int32 I = Kinds[K].First; I < PaneCount; ++I)
            if (Kinds[K].Mesh == FName(Panes[I].Mesh)) Stock->Rows[K].Add({FVector(Panes[I].X, Panes[I].Y, Panes[I].Z), Panes[I].Yaw, Panes[I].Wide, Panes[I].High, Panes[I].Kind});
        const FHouse* const One = Houses.FindByPredicate([K](const FHouse& H) { return H.Kind == K && H.Is.IsValid(); });
        UStaticMesh* const Mesh = One ? One->Is->GetStaticMesh() : nullptr;
        if (Mesh && !Shape(*Mesh, Stock->Points[K], Stock->Tris[K])) { Stock->Tris[K].Reset(); UE_LOG(LogTemp, Display, TEXT("PALM_ROOFS shape=%d has no triangles, those houses stay as they are"), K); }
    }
    Houses.RemoveAll([this](const FHouse& H) { return (!H.Is.IsValid() && !H.Many.IsValid()) || Stock->Tris[H.Kind].Num() == 0; });
    const APlayerController* const PC = GetWorld()->GetFirstPlayerController();
    const FVector Near = PC && PC->GetPawn() ? PC->GetPawn()->GetActorLocation() : PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
    for (int32 I = 0; I < Houses.Num(); ++I)
    {
        const FTransform& At = Houses[I].At;
        Stock->Sites.Add({Houses[I].Kind, At.GetLocation(), At.Rotator().Yaw, At.GetScale3D().X});
        Order.Add(I);
        if (Houses[I].Copy == INDEX_NONE) Stock->Added = I + 1;
    }
    Order.Sort([this, &Near](int32 A, int32 B) { return FVector::DistSquared2D(Stock->Sites[A].At, Near) < FVector::DistSquared2D(Stock->Sites[B].At, Near); });
    for (const PalmMapBeach::FRoadRect& R : PalmMapBeach::RoadRects) Stock->Roads.Add({R.X, R.Y, R.yawDeg, R.halfLength, R.halfWidth});
    if (const UPalmWestEnd* const West = GetWorld()->GetSubsystem<UPalmWestEnd>())
        for (const FPalmShopSite& Site : West->Sites())
            // Some have an upright sign beside them as well, on the one side or the other (UPalmWestEnd::Shop).
            Stock->Shops.Add({Site.At.GetLocation(), Site.At.GetUnitAxis(EAxis::X), Site.At.TransformPosition(FVector(0., Site.Row % 2 ? 352. : -352., 0.)), Site.Lot == 2 || Site.Lot == 5 || Site.Lot == 6});
    Stock->Made.SetNum(Houses.Num());
    Plan = UE::Tasks::Launch(UE_SOURCE_LOCATION, [Into = Stock]() { Into->Plan(); }, UE::Tasks::ETaskPriority::BackgroundHigh);
}

bool UPalmRoofs::Step()
{
    switch (Stage)
    {
    case EStage::Waits:
    {
        if (Kinds.Num() == 0)
            for (int32 I = 0; I < PaneCount; ++I)
            {
                const FName Mesh(Panes[I].Mesh);
                if (!Kinds.ContainsByPredicate([Mesh](const FKind& K) { return K.Mesh == Mesh; })) Kinds.Add({Mesh, I});
            }
        // The shops come first: they need their places on the walls. So do the houses that are added behind the streets.
        const UPalmWestEnd* const West = GetWorld()->GetSubsystem<UPalmWestEnd>();
        const IConsoleVariable* const Town = IConsoleManager::Get().FindConsoleVariable(TEXT("palm.FarTown"));
        int32 There = Town && Town->GetInt() != 0 ? 0 : AddedCount;
        if (There < AddedCount) for (const UInstancedStaticMeshComponent* const Many : Added()) There += Many->GetInstanceCount();
        ++Waited;
        if ((West && West->Raised() == 0 && Waited < 160) || (There < AddedCount && Waited < 420)) return true;
        UMaterialInterface* const New = LoadObject<UMaterialInterface>(nullptr, NewPaint, nullptr, LOAD_NoWarn | LOAD_Quiet);
        UMaterialInterface* const Base = New ? New : LoadObject<UMaterialInterface>(nullptr, OldPaint);
        bFailed = !Base || Kinds.Num() == 0;
        Holder = bFailed ? nullptr : PalmTinyHolder(*GetWorld());
        bFailed |= !Holder;
        if (bFailed) { UE_LOG(LogTemp, Display, TEXT("PALM_ROOFS nothing to do paint=%d kinds=%d"), Base ? 1 : 0, Kinds.Num()); return true; }
        bNew = New != nullptr;
        Plaster = LoadObject<UMaterialInterface>(nullptr, WallPaint, nullptr, LOAD_NoWarn | LOAD_Quiet);
        Skin = UMaterialInstanceDynamic::Create(Base, this);
        Stage = EStage::Looks;
        return false;
    }
    case EStage::Looks:
        if (!Look()) return false;
        if (Houses.Num()) Borrow();
        Stage = EStage::Reads;
        return false;
    case EStage::Reads:
        if (Houses.Num() == 0) { UE_LOG(LogTemp, Display, TEXT("PALM_ROOFS none of the houses is here")); bFailed = true; return true; }
        Read();
        PalmCity::Did(TEXT("roof shapes"));
        Stage = EStage::Plans;
        return true;
    case EStage::Plans:
        if (!Plan.IsCompleted()) return true;
        Paint();
        for (int32 K = 0; K < Stock->Shapes.Num(); ++K)
        {
            int32 Rows = 0, Ledges = 0;
            for (const FPalmHouseWall& Wall : Stock->Shapes[K].Walls) { Rows += Wall.Rows.Num(); Ledges += Wall.Ledges.Num(); }
            UE_LOG(LogTemp, Display, TEXT("PALM_ROOFS shape=%d tris=%d panes=%d walls=%d rows=%d ledges=%d level=%.0f"), K, Stock->Tris[K].Num() / 3, Stock->Rows[K].Num(), Stock->Shapes[K].Walls.Num(), Rows, Ledges, Stock->Shapes[K].Level);
        }
        for (int32 I = 0; I < Houses.Num(); ++I) Houses[I].Scheme = Stock->Orders[I].Scheme;
        Lend();         // before the first wall is dyed: from then on they copy it
        Jobs.SetNum(Houses.Num());
        Stage = EStage::Builds;
        return false;
    case EStage::Builds:
        return Raise();
    default:
        return true;
    }
}

bool UPalmRoofs::Raise()
{
    // Some ahead, not all: a house takes a lot of room until it is a mesh.
    for (; Asked < Order.Num() && Asked < Next + Ahead; ++Asked)
        Jobs[Order[Asked]] = UE::Tasks::Launch(UE_SOURCE_LOCATION, [Into = Stock, I = Order[Asked]]() { Into->Make(I); }, UE::Tasks::ETaskPriority::BackgroundHigh);
    if (Next >= Order.Num())
    {
        int32 Storeys = 0, Corners = 0, Borrowed = 0;
        for (const FHouse& House : Houses) Borrowed += House.Copy != INDEX_NONE ? 1 : 0;
        for (const FPalmHouseOrder& Each : Stock->Orders) { Storeys += Each.Storeys > 0 ? 1 : 0; Corners += Each.Corner != INDEX_NONE ? 1 : 0; }
        UE_LOG(LogTemp, Display, TEXT("PALM_ROOFS done houses=%d added=%d shapes=%d raised=%d corners=%d boards=%d keeps=%d ground=%d big_tris=%d fine_tris=%d paint=%s plaster=%d walls=%d dyes=%d plan_ms=%.0f build_ms=%.0f black=%d"),
            Houses.Num(), Borrowed, Kinds.Num(), Storeys, Corners, Bare.Num(), Stock->Keeps, Stock->bGround ? 1 : 0, Big, Fine, bNew ? TEXT("new") : TEXT("old"), WearIs ? 1 : 0, Dyed.Num(), Dyes.Num(), Stock->Took * 1000., Seconds * 1000., Black.bNow ? 1 : 0);
        Stock.Reset();
        Jobs.Reset();
        ++Risen;
        Stage = EStage::Stands;
        return true;
    }
    const int32 I = Order[Next];
    if (!Jobs[I].IsCompleted()) return true;
    FHouse& House = Houses[I];
    FStock::FMade& Made = Stock->Made[I];
    if (UInstancedStaticMeshComponent* const Many = House.Is.IsValid() ? nullptr : House.Many.Get())
    {
        House.Is = Put(Many->GetStaticMesh(), House.At, 0.f, true, true, true);
        if (House.Is.IsValid()) Swap(House, true);
    }
    UStaticMeshComponent* const Part = House.Is.Get();
    if (Part && !House.bFine)
    {
        House.bShades = Shades(House, Eye());
        House.Outline = Put(Made.Big.Mesh(this, Skin, Made.Solids), House.At, 0.f, true, House.bShades);
        Big += Made.Big.Tris;
        if (bColour) Dye(House);
        const double Size = House.At.GetScale3D().X;
        for (const FPalmHouseDress::FBoard& Each : Made.Boards) Bare.Add({House.At.TransformPosition(Each.At), House.At.TransformVectorNoScale(Each.Out), Each.Wide * Size, Each.High * Size, Each.bUpright});
        House.bFine = true;
        PalmCity::Did(TEXT("house outline"));
        if (Made.Fine.Num() > 0) return false;
    }
    else if (Part && Made.Fine.Num() > 0)
    {
        const FPalmHouseCast Its = Made.Fine.Pop();
        if (UStaticMeshComponent* const Small = Put(Its.Mesh(this, Skin), House.At, FarWas, false)) Fines.Add(Small);
        Fine += Its.Tris;
        PalmCity::Did(TEXT("house details"));
        if (Made.Fine.Num() > 0) return false;
    }
    Made = FStock::FMade();
    ++Next;
    return false;
}

UStaticMeshComponent* UPalmRoofs::Put(UStaticMesh* Mesh, const FTransform& At, float Far, bool bLarge, bool bShade, bool bHouse)
{
    if (!Mesh || !IsValid(Holder)) return nullptr;
    // An added house stays an instance, now the only one of its part: whoever goes through the houses of the map leaves it out as before, whenever that is.
    UInstancedStaticMeshComponent* const One = bHouse ? NewObject<UInstancedStaticMeshComponent>(Holder, NAME_None, RF_Transient) : nullptr;
    UStaticMeshComponent* const Part = One ? One : NewObject<UStaticMeshComponent>(Holder, NAME_None, RF_Transient);
    Holder->AddInstanceComponent(Part);
    Part->SetMobility(EComponentMobility::Movable);
    Part->SetStaticMesh(Mesh);
    // A balcony stops the camera and a bullet; the things on it stop nothing.
    if (bLarge) Part->SetCollisionProfileName(TEXT("BlockAll")); else Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Part->SetGenerateOverlapEvents(false);
    Part->SetCanEverAffectNavigation(false);
    Part->SetCastShadow(bShade);
    Part->SetReceivesDecals(bHouse);
    // The light that comes back from the street, and the pictures in the paint of the cars, know the walls alone.
    if (!bHouse)
    {
        Part->SetVisibleInRayTracing(false);
        Part->bAffectDistanceFieldLighting = false;
        Part->bAffectDynamicIndirectLighting = false;
    }
    Part->SetupAttachment(Holder->GetRootComponent());
    Part->SetRelativeTransform(At);
    if (Far > 0.f) Part->SetCullDistance(Far);
    if (One) One->AddInstance(FTransform::Identity);
    Part->RegisterComponent();
    return Part;
}

UMaterialInstanceDynamic* UPalmRoofs::Paint()
{
    // Their numbers are heights and shares, not colours.
    const auto Numbers = [](FIntPoint Size, TArray<TArray<FColor>>& From, TextureAddress Edge)
    {
        UTexture2D* const Picture = FPalmPaper::Texture(Size, From, true);
        From.Empty();
        if (!Picture) return Picture;
        Picture->SRGB = false;
        Picture->AddressX = Picture->AddressY = Edge;
        Picture->UpdateResource();
        return Picture;
    };
    GrainIs = Numbers(FIntPoint(GrainSide, GrainSide), Stock->Grain, TextureAddress::TA_Wrap);
    WearRows = Stock->WearRows;
    WearIs = GrainIs ? Numbers(FIntPoint(PalmHouseWear::Wide, PalmHouseWear::High * WearRows), Stock->Wear, TextureAddress::TA_Clamp) : nullptr;
    Boxes.Reset();
    for (const FPalmHouseShape& Each : Stock->Shapes) Boxes.Add(Each.Bounds);
    if (bNew)
    {
        if (GrainIs)
        {
            Skin->SetTextureParameterValue(TEXT("Grain"), GrainIs);
            Skin->SetScalarParameterValue(TEXT("Bump"), 1.f);
        }
        Skin->SetVectorParameterValue(TEXT("Tint"), FLinearColor(Lime, Lime, Lime));
        return Skin;
    }
    // A square for each ink; what shines has a second picture.
    TArray<FColor> Seen, Lamps;
    for (int32 I = 0; I < 256; ++I)
    {
        const bool bInk = I < PalmHouseInk::Inks, bLamp = bInk && PalmHouseInk::Kind(I) % 16 >= 12;
        const FColor Is = bInk ? PalmHouseInk::Seen(I).QuantizeRound() : FColor::Black;
        Seen.Add(bLamp ? FColor(20, 26, 30) : Is);
        Lamps.Add(bLamp ? Is : FColor::Black);
    }
    if (UTexture2D* const Picture = FPalmPaper::Texture(FIntPoint(16, 16), {Seen})) Skin->SetTextureParameterValue(TEXT("Albedo"), Picture);
    if (UTexture2D* const Picture = FPalmPaper::Texture(FIntPoint(16, 16), {Lamps})) Skin->SetTextureParameterValue(TEXT("EmissiveMap"), Picture);
    Skin->SetVectorParameterValue(TEXT("Tint"), FLinearColor(Lime, Lime, Lime));
    Skin->SetVectorParameterValue(TEXT("Glow"), FLinearColor::Black);
    Skin->SetVectorParameterValue(TEXT("UVScale"), FLinearColor(1.f, 1.f, 0.f, 0.f));
    Skin->SetVectorParameterValue(TEXT("UVOffset"), FLinearColor(0.f, 0.f, 0.f, 0.f));
    Skin->SetScalarParameterValue(TEXT("Roughness"), .74f);
    Skin->SetScalarParameterValue(TEXT("Metallic"), 0.f);
    Skin->SetScalarParameterValue(TEXT("Opacity"), 1.f);
    Skin->SetScalarParameterValue(TEXT("UseSurfaceMask"), 0.f);
    return Skin;
}

void UPalmRoofs::Light()
{
    const float Dark = NightOf(GetWorld()), Wet = PalmCity::Now(GetWorld()).Wet;
    if (!Skin || (FMath::Abs(Dark - DarkWas) < .02f && FMath::Abs(Wet - WetWas) < .02f)) return;
    DarkWas = Dark;
    WetWas = Wet;
    // By dusk the first lamps are on.
    if (bNew) { Skin->SetScalarParameterValue(TEXT("Glow"), 3.6f * Dark); Skin->SetScalarParameterValue(TEXT("Wet"), Wet); }
    else { Skin->SetVectorParameterValue(TEXT("Glow"), FLinearColor::White * (1.1f * Dark)); Skin->SetScalarParameterValue(TEXT("Roughness"), FMath::Lerp(.74f, .38f, Wet)); }
    if (WearIs) for (UMaterialInstanceDynamic* const Each : Dyes) if (Each) Each->SetScalarParameterValue(TEXT("Wet"), Wet);
}

UMaterialInstanceDynamic* UPalmRoofs::Weather(const UMaterialInterface& From)
{
    TArray<UTexture*, TInlineAllocator<3>> Its;
    const FName Names[] = {TEXT("Base Color"), TEXT("RMAM"), TEXT("Normal")};
    for (const FName& Name : Names)
    {
        UTexture* Picture = nullptr;
        if (!From.GetTextureParameterValue(FHashedMaterialParameterInfo(Name), Picture) || !Picture) return nullptr;
        Its.Add(Picture);
    }
    UMaterialInstanceDynamic* const New = UMaterialInstanceDynamic::Create(Plaster, this);
    if (!New) return nullptr;
    for (int32 I = 0; I < Its.Num(); ++I) New->SetTextureParameterValue(Names[I], Its[I]);
    New->SetTextureParameterValue(TEXT("Grain"), GrainIs);
    New->SetTextureParameterValue(TEXT("Wear"), WearIs);
    New->SetScalarParameterValue(TEXT("Age"), AgeWas);
    New->SetScalarParameterValue(TEXT("Wet"), FMath::Max(0.f, WetWas));
    return New;
}

// Whoever painted a wall before us, or does it later, has its paint kept, and gets it back.
void UPalmRoofs::Dye(FHouse& House)
{
    UStaticMeshComponent* const Part = House.Is.Get();
    for (int32 Slot = 0; Part && Slot < Part->GetNumMaterials(); ++Slot)
    {
        UMaterialInterface* const Now = Part->GetMaterial(Slot);
        const UMaterialInstanceDynamic* const Made = Cast<UMaterialInstanceDynamic>(Now);
        if (!Now || (Made && Dyes.Contains(Made))) continue;
        UMaterialInterface* const Base = Made && Made->Parent ? Made->Parent.Get() : Now;
        FLinearColor Old;
        if (Base->GetName().Contains(TEXT("Roof")) || !Base->GetVectorParameterValue(FHashedMaterialParameterInfo(Albedo), Old)) continue;
        const FLinearColor Colour = Stain(House.Scheme, Old.A);
        int32 Its = INDEX_NONE;
        for (int32 I = 0; I < Dyes.Num(); ++I) if (DyedFrom[I] == Base && (DyeScheme[I] == House.Scheme || DyeScheme[I] == INDEX_NONE)) Its = I;
        if (Its == INDEX_NONE)
        {
            UMaterialInstanceDynamic* const Aged = WearIs ? Weather(*Base) : nullptr;
            UMaterialInstanceDynamic* const New = Aged ? Aged : UMaterialInstanceDynamic::Create(Base, this);
            if (!New) continue;
            if (!Aged) New->SetVectorParameterValue(Albedo, Colour);
            Its = Dyes.Add(New);
            DyedFrom.Add(Base);
            DyeScheme.Add(Aged ? INDEX_NONE : House.Scheme);
        }
        if (DyeScheme[Its] == INDEX_NONE && Boxes.IsValidIndex(House.Kind))
        {
            // One plaster for all: the house itself brings its colour, how large it is, and where in the picture its shape is. The grain begins elsewhere on each.
            const FBox& Box = Boxes[House.Kind];
            const FVector Size = Box.GetSize().ComponentMax(FVector::OneVector);
            Part->SetCustomPrimitiveDataVector4(0, FVector4(Colour.R, Colour.G, Colour.B, 1.));
            Part->SetCustomPrimitiveDataVector4(4, FVector4(Box.Min.X, Box.Min.Y, 1. / Size.X, 1. / Size.Y));
            Part->SetCustomPrimitiveDataVector4(8, FVector4(1. / FMath::Max(1., Box.Max.Z), FMath::Frac(House.Scheme * .377 + House.At.GetLocation().X * .00137), double(House.Kind) / WearRows, 1. / WearRows));
        }
        UMaterialInterface* const Was = Part->OverrideMaterials.IsValidIndex(Slot) ? Part->OverrideMaterials[Slot].Get() : nullptr;
        const int32 Known = Dyed.IndexOfByPredicate([Part, Slot](const FDyed& D) { return D.Part == Part && D.Slot == Slot; });
        if (Known != INDEX_NONE) Were[Known] = Was; else { Dyed.Add({Part, Slot}); Were.Add(Was); }
        Part->SetMaterial(Slot, Dyes[Its]);
    }
}

// UPalmFarTown puts up some for each shape in one part, and has them copy the paint of three of that shape. Plaster asks the part itself for its colour, and one that was
// never told any is black. So they are told those of three such houses, and to look at the clean place of the picture, for one part is several houses there.
void UPalmRoofs::Lend() const
{
    if (!WearIs) return;
    constexpr int32 Paints = 3, Numbers = 12;
    TArray<int32> Given;
    Given.Init(0, Kinds.Num());
    for (UInstancedStaticMeshComponent* const Many : Added())
    {
        if (Many->GetOwner() == Holder) continue;
        const int32 Kind = Kinds.IndexOfByPredicate([Name = Many->GetStaticMesh()->GetFName()](const FKind& K) { return K.Mesh == Name; }), Which = Given[Kind]++;
        if (Many->GetCustomPrimitiveData().Data.Num() >= Numbers) continue;
        TArray<int32> Same;
        for (const FHouse& House : Houses) if (House.Kind == Kind && House.Copy == INDEX_NONE) Same.Add(House.Scheme);
        if (Same.Num() == 0) continue;
        const FLinearColor Colour = Stain(Same[FMath::Min(Which, Paints - 1) * Same.Num() / Paints], 1.f);
        Many->SetCustomPrimitiveDataVector4(0, FVector4(Colour.R, Colour.G, Colour.B, 1.));
        Many->SetCustomPrimitiveDataVector4(4, FVector4(0., 0., 0., 0.));
        Many->SetCustomPrimitiveDataVector4(8, FVector4(0., FMath::Frac(Kind * .377 + Which * .21), 1. - .5 / WearRows, 0.));
    }
}

void UPalmRoofs::Bleach()
{
    for (int32 I = 0; I < Dyed.Num(); ++I)
        if (UStaticMeshComponent* const Part = Dyed[I].Part.Get(); Part && Dyes.Contains(Cast<UMaterialInstanceDynamic>(Part->GetMaterial(Dyed[I].Slot)))) Part->SetMaterial(Dyed[I].Slot, Were[I]);
    Dyed.Reset();
    Were.Reset();
}

void UPalmRoofs::Show(bool bShow)
{
    bShown = bShow;
    if (IsValid(Holder))
    {
        Holder->SetActorHiddenInGame(!bShow);
        Holder->SetActorEnableCollision(bShow);
    }
    for (const FHouse& House : Houses) if (House.Is.IsValid()) Swap(House, bShow);
    if (!bShow) Bleach();
    else if (bColour) for (FHouse& House : Houses) Dye(House);
    ++Risen;
    UE_LOG(LogTemp, Display, TEXT("PALM_ROOFS on=%d houses=%d walls=%d"), bShow ? 1 : 0, Houses.Num(), Dyed.Num());
}

float UPalmRoofs::Reach() const
{
    // A long lens brings a house near: a film of a street has its frames and rails as far off as one sees them. In steps, for a zoom.
    const APlayerController* const PC = GetWorld()->GetFirstPlayerController();
    const float Fov = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetFOVAngle() : 90.f;
    const float Zoom = FMath::Tan(FMath::DegreesToRadians(33.f)) / FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(Fov, 5.f, 160.f) * .5f));
    return FMath::Clamp(CVarRoofsFar.GetValueOnGameThread(), 2000.f, 100000.f) * FMath::Clamp(FMath::RoundToFloat(Zoom * 4.f) * .25f, 1.f, 1.75f);
}

FVector UPalmRoofs::Eye() const
{
    const APlayerController* const PC = GetWorld()->GetFirstPlayerController();
    return PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
}

// What throws a shadow is drawn once more for the sun and for every lamp, seen or not. Beyond the reach of the details the wall of the house throws one, and that will do.
bool UPalmRoofs::Shades(const FHouse& House, const FVector& From) const
{
    const UStaticMeshComponent* const Part = House.Is.Get();
    return Part && Part->Bounds.GetBox().ComputeSquaredDistanceToPoint(From) < FMath::Square(double(FarWas) + (House.bShades ? 2500. : 0.));
}

void UPalmRoofs::Keep()
{
    const double Now = FPlatformTime::Seconds();
    const FVector From = Eye();
    // A cut to another street does not wait.
    if (Houses.Num() == 0 || (Now < LooksAt && FVector::DistSquared(From, EyeWas) < FMath::Square(4000.))) return;
    LooksAt = Now + .5;
    EyeWas = From;
    // The added houses were taken away, or put up anew: so we begin again.
    if (Houses.ContainsByPredicate([](const FHouse& H) { return H.Copy != INDEX_NONE && !H.Many.IsValid(); })) { Clear(); return; }
    Light();
    for (FHouse& House : Houses)
        if (const bool bTo = Shades(House, From); bTo != House.bShades)
        {
            House.bShades = bTo;
            if (UStaticMeshComponent* const Part = House.Outline.Get()) Part->SetCastShadow(bTo);
        }
    // Others paint walls, too, when the light or the map changes.
    for (int32 I = 0; I < 8 && bColour; ++I) { Turn = (Turn + 1) % Houses.Num(); Dye(Houses[Turn]); }
    // Every fourth time: some may have been added just now.
    if (Turn % 32 < 8) Lend();
}

void UPalmRoofs::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UWorld* const World = GetWorld();
    if (!World || !World->HasBegunPlay() || !PalmMap::Of(World).bLanes) return;
    const bool bOn = CVarRoofs.GetValueOnGameThread() != 0;
    if (Stage == EStage::Stands && bOn != bShown) Show(bOn);
    if (!bOn)
    {
        if (Stage != EStage::Waits && Stage != EStage::Stands) Clear();
        return;
    }
    if (const float Far = Reach(); Far != FarWas)
    {
        FarWas = Far;
        for (const TWeakObjectPtr<UStaticMeshComponent>& Each : Fines) if (UStaticMeshComponent* const Part = Each.Get()) Part->SetCullDistance(Far);
    }
    if (const float Age = FMath::Clamp(CVarRoofsAge.GetValueOnGameThread(), 0.f, 2.f); Age != AgeWas)
    {
        AgeWas = Age;
        if (WearIs) for (UMaterialInstanceDynamic* const Each : Dyes) if (Each) Each->SetScalarParameterValue(TEXT("Age"), Age);
    }
    if (const bool bTo = CVarRoofsColour.GetValueOnGameThread() != 0; bTo != bColour)
    {
        bColour = bTo;
        if (!bColour) Bleach();
        else if (Stage == EStage::Stands) for (FHouse& House : Houses) Dye(House);
    }
    if (Stage == EStage::Stands) { Keep(); return; }
    if (!Black.Look(World) || !Black.bGround || bFailed) return;
    const double From = FPlatformTime::Seconds();
    // A second of meshes: behind the black picture, where a frame is long anyhow, we take more than one share, so that all stand before it lifts.
    for (int32 Share = 0; Share < (Black.bNow ? SharesInTheDark : 1); ++Share) if (Black.Build([this]() { return Step(); })) break;
    Seconds += FPlatformTime::Seconds() - From;
}
