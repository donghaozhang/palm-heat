#include "PalmRoadWear.h"

#include "PalmCityState.h"
#include "PalmMap.h"
#include "PalmMapBeach_Lanes.inl"
#include "PalmStreetWater.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DecalComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/DecalActor.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Tasks/Task.h"
#include "UObject/UObjectIterator.h"

#include "PalmRoadWearPaint.inl"

namespace
{
TAutoConsoleVariable<int32> CVarRoadWear(TEXT("palm.RoadWear"), 1,
    TEXT("1 = roads show their age: polished tracks, oil, cracks filled with tar, patches, rubber; and worn lines where the map has painted none. 0 = as the map has them."));

TAutoConsoleVariable<int32> CVarTracks(TEXT("palm.RoadDetail.Tracks"), 1,
    TEXT("1 = the tracks the wheels have rolled into the lanes are darker and a little smoother than the road, wander, swell and fade, and are heaviest where cars brake. 0 = the even, pale ones of before."));
TAutoConsoleVariable<int32> CVarSeams(TEXT("palm.RoadDetail.Seams"), 1,
    TEXT("1 = the tar in cracks and round patches breaks off and runs over, and is painted a centimetre a point near the camera. 0 = the even strokes of before."));
TAutoConsoleVariable<int32> CVarCovers(TEXT("palm.RoadDetail.Covers"), 1,
    TEXT("1 = every cover in the road has its own tread, size, turn and wear, and newer asphalt round it. 0 = the one picture for all of before."));

TAutoConsoleVariable<int32> CVarBuried(TEXT("palm.RoadDetail.Buried"), 1,
    TEXT("1 = in the rain the old cracks do not come through the newer asphalt of a patch or round a cover. 0 = they do. On a dry road it is the same."));

// palm.RoadDetail 0 takes these with it.
int32 Wanted()
{
    static const IConsoleVariable* const All = IConsoleManager::Get().FindConsoleVariable(TEXT("palm.RoadDetail"));
    if (All && All->GetInt() == 0) return 0;
    return (CVarTracks.GetValueOnGameThread() != 0 ? 1 : 0) | (CVarSeams.GetValueOnGameThread() != 0 ? 2 : 0) | (CVarCovers.GetValueOnGameThread() != 0 ? 4 : 0);
}

constexpr float TileLong = 1024.f, TileReach = 2800.f, CoverReach = 4600.f;
constexpr float RoadReach = 24000.f;                    // from the camera to the piece
constexpr float Across = 5.f, Under = 1.5f;             // half as high as the box is, and how far below the road its middle lies: what stands on the road stays clean
// As rough as the asphalt round it. Smoother, as tar and oil are, they threw the low sky at whoever looks along the road, and dark seams were white scribbles.
constexpr float Grain = .82f;
float Iron(float Wet) { return FMath::Lerp(.88f, .42f, Wet); }
// But in the rain it is as wet as the rest. As rough as before it caught the lamps from everywhere, and a dark seam was a pale line on the black road.
float Rough(float Wet) { return FMath::Lerp(Grain, .45f, Wet); }
// The dark water of the rain lies on it, and by day old paint would be gone under that. By night the lamps hang right over the street: as bright as by day the lines were lit
// tubes on the black road. Now they are what the yellow kerb beside them is.
FLinearColor Tone(float Wet, float Dark) { return FLinearColor::White * FMath::Lerp(1.f, FMath::Lerp(1.5f, .8f, Dark), Wet); }

float AwayFrom(const PalmMapBeach::FRoadRect& R, const FVector& Eye)
{
    const float Turn = FMath::DegreesToRadians(R.yawDeg), Dx = float(Eye.X) - R.X, Dy = float(Eye.Y) - R.Y, C = FMath::Cos(Turn), S = FMath::Sin(Turn);
    return FMath::Sqrt(FMath::Square(FMath::Max(FMath::Abs(Dx * C + Dy * S) - R.halfLength, 0.f)) + FMath::Square(FMath::Max(FMath::Abs(Dy * C - Dx * S) - R.halfWidth, 0.f)));
}

// The lanes that run along this road. One without any, a lay-by or a short bend, stays as it is.
TArray<PalmWearPaint::FRun> RunsOn(const PalmMapBeach::FRoadRect& R, int32* First = nullptr)
{
    TArray<PalmWearPaint::FRun> Runs;
    const float Turn = FMath::DegreesToRadians(R.yawDeg), C = FMath::Cos(Turn), S = FMath::Sin(Turn);
    for (const PalmMapBeach::FLane& Lane : PalmMapBeach::Lanes)
    {
        const float Ax = Lane.az * 100.f - R.X, Ay = Lane.ax * 100.f - R.Y, Bx = Lane.bz * 100.f - R.X, By = Lane.bx * 100.f - R.Y;
        const float La = Ax * C + Ay * S, Wa = Ay * C - Ax * S, Lb = Bx * C + By * S, Wb = By * C - Bx * S;
        if (FMath::Abs(Wa - Wb) > .06f * FMath::Abs(La - Lb) || FMath::Abs(.5f * (Wa + Wb)) > R.halfWidth - 120.f) continue;
        if (FMath::Min(FMath::Max(La, Lb), R.halfLength) - FMath::Max(FMath::Min(La, Lb), -R.halfLength) < 300.f) continue;
        if (First && Runs.Num() == 0) *First = Lane.id;
        Runs.Add({.5f * (Wa + Wb), FMath::Min(La, Lb), FMath::Max(La, Lb), Lb > La ? 1.f : -1.f, Lane.junctionB >= 0});
    }
    return Runs;
}

// Where the map's own puddles are: known by the word in the name of what they are painted with. A cover in the middle of one would be the lid of a pond.
TArray<FVector3f> PoolsOf(const UWorld& World)
{
    TArray<FVector3f> Pools;
    for (TObjectIterator<UDecalComponent> It; It; ++It)
    {
        if (It->GetWorld() != &World || !It->GetOwner() || !It->GetOwner()->IsA<ADecalActor>()) continue;
        const UMaterialInterface* Look = It->GetDecalMaterial();
        while (const UMaterialInstanceDynamic* const Ours = Cast<UMaterialInstanceDynamic>(Look)) Look = Ours->Parent;
        if (!Look || !Look->GetName().Contains(TEXT("Puddle"))) continue;
        const FVector At = It->GetComponentLocation(), Size = It->DecalSize * It->GetComponentScale().GetAbs();
        Pools.Emplace(float(At.X), float(At.Y), .7f * float(FMath::Max(Size.Y, Size.Z)) + 40.f);
    }
    return Pools;
}

FAutoConsoleCommandWithWorldAndArgs CmdRoadWearStatus(TEXT("palm.RoadWear.Status"), TEXT("The age of the roads: how many pieces are up."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
    {
        const UPalmRoadWear* const Wear = World ? World->GetSubsystem<UPalmRoadWear>() : nullptr;
        UE_LOG(LogTemp, Display, TEXT("PALM_ROADWEAR status %s"), Wear ? *Wear->Status() : TEXT("none"));
    }));
}

bool UPalmRoadWear::Begin(UWorld& World)
{
    if (IsValid(Holder)) return true;
    Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/CityBeachStrip/Materials/Decals/Puddles/MI_RoadPuddle02.MI_RoadPuddle02"));
    Smooth = PalmWaterPaint::Plain(FColor(255, 0, 255));        // how rough, how much of a metal, how shaded
    Level = PalmWaterPaint::Plain(FColor(128, 128, 255));
    Holder = Base && Smooth && Level && GPixelFormats[PF_DXT5].Supported ? PalmTinyHolder(World) : nullptr;
    if (!Holder)
    {
        bMissing = true;
        UE_LOG(LogTemp, Warning, TEXT("PALM_ROADWEAR nothing to paint with: the roads stay clean"));
        return false;
    }
    Metal.Reset(); MetalLooks.Reset(); IronMaps.Reset();
    Buried.Reset(); BuriedLooks.Reset(); BuriedMaps.Reset();
    Decals.Reset(); Decals.SetNum(Kept);
    Looks.Reset(); Looks.SetNum(Kept);
    Maps.Reset(); Maps.SetNum(Kept);
    Sheens.Reset(); Sheens.SetNum(Kept);
    Closes.Reset(); Closes.SetNum(Tiles + Covers);
    CloseDecals.Reset(); CloseDecals.SetNum(Tiles + Covers);
    CloseLooks.Reset(); CloseLooks.SetNum(Tiles + Covers);
    CloseMaps.Reset(); CloseMaps.SetNum((Tiles + Covers) * Maps3);
    Pieces.Reset(); Pieces.SetNum(Kept);
    FindLines(World);
    FindPaint(World);
    Driven.Init(false, PalmMapBeach::RoadRectCount);
    int32 Roads = 0, Bare = 0, Planned = 0;
    TArray<PalmWearPaint::FStreet> Streets;
    for (int32 I = 0; I < PalmMapBeach::RoadRectCount; ++I)
    {
        PalmWearPaint::FStreet Street;
        Street.Road = I;
        Street.Runs = RunsOn(PalmMapBeach::RoadRects[I], &Street.Seed);
        Driven[I] = Street.Runs.Num() > 0;
        if (Driven[I]) Streets.Add(MoveTemp(Street));
        Roads += Driven[I] ? 1 : 0;
        Bare += Driven[I] && !Lined[I] ? 1 : 0;
    }
    const TArray<FVector3f> Pools = PoolsOf(World);
    PalmWearPaint::PlanLids(Streets, Pools);
    Lids.Reset();
    Lids.SetNum(PalmMapBeach::RoadRectCount);
    for (PalmWearPaint::FStreet& Street : Streets) { Planned += Street.Lids.Num(); Lids[Street.Road] = MoveTemp(Street.Lids); }
    UE_LOG(LogTemp, Display, TEXT("PALM_ROADWEAR begins roads=%d without_lines=%d covers=%d clear_of_pools=%d"), Roads, Bare, Planned, Pools.Num());
    return true;
}

// The map's lines are flat meshes, eight metres long, one after the other. Known by a sum of how their names begin: the names are the map's and do not belong here.
void UPalmRoadWear::FindLines(UWorld& World)
{
    Lined.Init(false, PalmMapBeach::RoadRectCount);
    TMap<const UStaticMesh*, bool> IsLine;
    const auto Note = [this](const FVector& At)
    {
        for (int32 I = 0; I < PalmMapBeach::RoadRectCount; ++I)
        {
            const PalmMapBeach::FRoadRect& R = PalmMapBeach::RoadRects[I];
            const float Turn = FMath::DegreesToRadians(R.yawDeg), Dx = float(At.X) - R.X, Dy = float(At.Y) - R.Y, C = FMath::Cos(Turn), S = FMath::Sin(Turn);
            if (FMath::Abs(Dx * C + Dy * S) < R.halfLength && FMath::Abs(Dy * C - Dx * S) < 130.f) Lined[I] = true;
        }
    };
    for (TObjectIterator<UStaticMeshComponent> It; It; ++It)
    {
        const UStaticMesh* const Mesh = It->GetStaticMesh();
        if (!Mesh || It->GetWorld() != &World) continue;
        const bool* Known = IsLine.Find(Mesh);
        if (!Known) Known = &IsLine.Add(Mesh, FCrc::StrCrc32(*Mesh->GetName().Left(12).ToLower()) == 0x45429192u);
        if (!*Known) continue;
        const UInstancedStaticMeshComponent* const Many = Cast<UInstancedStaticMeshComponent>(*It);
        FTransform Each;
        if (!Many) Note(It->GetComponentLocation());
        else for (int32 I = 0; I < Many->GetInstanceCount(); ++I) if (Many->GetInstanceTransform(I, Each, true)) Note(Each.GetLocation());
    }
}

// The paint on the road is flat meshes, and what lies between road and stones would lie over them. Known by what they are made of first: the crossings have paint too, but are
// road first, and no patch lies there.
void UPalmRoadWear::FindPaint(UWorld& World)
{
    Paint.Reset();
    Darker.Reset();
    const auto Of = [](const UMaterialInterface* Look, const TCHAR* Word)
    {
        while (Look && !Look->GetName().Contains(Word))
        {
            const UMaterialInstance* const One = Cast<UMaterialInstance>(Look);
            Look = One ? One->Parent.Get() : nullptr;
        }
        return Look != nullptr;
    };
    for (TObjectIterator<UStaticMeshComponent> It; It; ++It)
    {
        const UStaticMesh* const Mesh = It->GetStaticMesh();
        if (!Mesh || It->GetWorld() != &World || It->GetNumMaterials() == 0) continue;
        const bool bPaint = Of(It->GetMaterial(0), TEXT("RoadMarkings"));
        bool bDarker = false;
        for (int32 K = 0; K < It->GetNumMaterials() && !bPaint && !bDarker; ++K) bDarker = Of(It->GetMaterial(K), TEXT("MI_RoadAsphalt_Light_WT"));
        if (!bPaint && !bDarker) continue;
        const FBox Box = Mesh->GetBoundingBox();
        const auto Note = [&](const FTransform& To)
        {
            const FVector Half = Box.GetExtent() * To.GetScale3D().GetAbs();
            (bPaint ? Paint : Darker).Add({FVector2D(To.TransformPosition(Box.GetCenter())), FVector2D(Half), To.Rotator().Yaw});
        };
        const UInstancedStaticMeshComponent* const Many = Cast<UInstancedStaticMeshComponent>(*It);
        FTransform Each;
        if (!Many) Note(It->GetComponentTransform());
        else for (int32 I = 0; I < Many->GetInstanceCount(); ++I) if (Many->GetInstanceTransform(I, Each, true)) Note(Each);
    }
}

TArray<FVector4f> UPalmRoadWear::Beside(int32 Road, const TArray<FVector4f>& Mends) const
{
    constexpr float Clear = 1.f, Least = 3.f;       // between it and the paint; and what is narrower than this is left out
    const PalmMapBeach::FRoadRect& R = PalmMapBeach::RoadRects[Road];
    TArray<FVector4f> Now = Mends;
    for (const FFlat& Line : Paint)
    {
        if (Now.IsEmpty()) break;
        const FVector2D At = (Line.At - FVector2D(R.X, R.Y)).GetRotated(-R.yawDeg);
        const double Turn = FMath::DegreesToRadians(Line.Yaw - R.yawDeg), C = FMath::Abs(FMath::Cos(Turn)), S = FMath::Abs(FMath::Sin(Turn));
        const float L0 = float(At.X - Line.Half.X * C - Line.Half.Y * S) - Clear, L1 = float(At.X + Line.Half.X * C + Line.Half.Y * S) + Clear;
        const float W0 = float(At.Y - Line.Half.X * S - Line.Half.Y * C) - Clear, W1 = float(At.Y + Line.Half.X * S + Line.Half.Y * C) + Clear;
        TArray<FVector4f> Next;
        for (const FVector4f& M : Now)
        {
            const float A0 = M.X - M.Z, A1 = M.X + M.Z, B0 = M.Y - M.W, B1 = M.Y + M.W;
            if (L0 >= A1 || L1 <= A0 || W0 >= B1 || W1 <= B0) { Next.Add(M); continue; }
            const auto Keep = [&Next](float From, float To, float Left, float Right) { if (To - From > Least && Right - Left > Least) Next.Emplace(.5f * (From + To), .5f * (Left + Right), .5f * (To - From), .5f * (Right - Left)); };
            const float M0 = FMath::Max(A0, L0), M1 = FMath::Min(A1, L1);
            Keep(A0, M0, B0, B1);
            Keep(M1, A1, B0, B1);
            Keep(M0, M1, B0, FMath::Max(B0, W0));
            Keep(M0, M1, FMath::Min(B1, W1), B1);
        }
        Now = MoveTemp(Next);
    }
    return Now;
}

// From this frame on nothing of it is drawn. What is painted is kept: switched on again it is there at once, and not one street after the other.
void UPalmRoadWear::Clear(const TCHAR* Why)
{
    if (!bOn) return;
    bOn = false;
    for (UDecalComponent* Part : Metal) if (IsValid(Part)) Part->SetVisibility(false);
    for (UDecalComponent* const Part : Buried) if (IsValid(Part)) Part->SetVisibility(false);
    for (UDecalComponent* const Decal : Decals) if (IsValid(Decal)) Decal->SetVisibility(false);
    for (UDecalComponent* const Decal : CloseDecals) if (IsValid(Decal)) Decal->SetVisibility(false);
    UE_LOG(LogTemp, Display, TEXT("PALM_ROADWEAR off: %s, hung=%d"), Why, Hung);
}

// When frames run late nothing new begins far away. What hangs stays: a street that loses its lines and gets them back would be worse than the time it costs.
void UPalmRoadWear::Choose(const FVector& Camera, bool bLate, float Within)
{
    struct FWish { float Away; int32 Road; };
    TArray<FWish, TInlineAllocator<64>> Wishes;
    for (int32 I = 0; I < PalmMapBeach::RoadRectCount; ++I)
        if (const float Away = AwayFrom(PalmMapBeach::RoadRects[I], Camera); Driven[I] && Away < RoadReach) Wishes.Add({Away, I});
    Wishes.Sort([](const FWish& A, const FWish& B) { return A.Away < B.Away; });
    if (Wishes.Num() > Most) Wishes.SetNum(Most);
    for (FPiece& Piece : Pieces)
    {
        const FWish* const Mine = Wishes.FindByPredicate([&Piece](const FWish& Wish) { return Wish.Road == Piece.Road; });
        Piece.bWanted = Mine != nullptr;
        if (Piece.Road != INDEX_NONE) Piece.Away = AwayFrom(PalmMapBeach::RoadRects[Piece.Road], Camera);
    }
    if (Painting) return;
    for (const FWish& Wish : Wishes)
    {
        if (Pieces.ContainsByPredicate([&Wish](const FPiece& Piece) { return Piece.Road == Wish.Road; })) continue;
        if (Wish.Away > (bLate ? FMath::Min(Within, 5000.f) : Within)) return;
        int32 Slot = Pieces.IndexOfByPredicate([](const FPiece& Piece) { return Piece.Road == INDEX_NONE; });
        if (Slot == INDEX_NONE)     // the farthest goes
            for (int32 I = 0; I < Pieces.Num(); ++I)
                if (!Pieces[I].bWanted && Pieces[I].Show <= 0.f && (Slot == INDEX_NONE || Pieces[I].Away > Pieces[Slot].Away)) Slot = I;
        if (Slot == INDEX_NONE) return;
        Pieces[Slot] = FPiece();
        Pieces[Slot].Road = Wish.Road;
        Pieces[Slot].Away = Wish.Away;
        Pieces[Slot].bWanted = true;
        if (Decals[Slot]) Decals[Slot]->SetVisibility(false);
        Start(Slot, Wish.Road);
        return;
    }
}

void UPalmRoadWear::Start(int32 Slot, int32 Road)
{
    const PalmMapBeach::FRoadRect& R = PalmMapBeach::RoadRects[Road];
    const TSharedRef<PalmWearPaint::FJob, ESPMode::ThreadSafe> Job = MakeShared<PalmWearPaint::FJob, ESPMode::ThreadSafe>();
    Job->Runs = RunsOn(R, &Job->Seed);
    Job->HalfLong = R.halfLength;
    Job->HalfWide = R.halfWidth;
    Job->Left = -R.halfLength;
    Job->Long = 2.f * R.halfLength;
    Job->Which = Shown;
    if (Shown & 4) Job->Lids = Lids[Road];
    Job->Road = Road;
    Job->bNeedIron = IronMaps.IsEmpty();
    Job->bLines = !Lined[Road];
    Job->Size = FIntPoint(FMath::Clamp(int32(FMath::RoundUpToPowerOfTwo(uint32(R.halfLength * 2.f / 8.f))), 512, 4096), 512);
    Painting = Job;
    PaintSlot = Slot;
    UE::Tasks::Launch(UE_SOURCE_LOCATION, [Job] { PalmWearPaint::Paint(*Job); Job->bDone = true; }, UE::Tasks::ETaskPriority::BackgroundLow);
}

void UPalmRoadWear::Collect()
{
    if (!Painting || !Painting->bDone) return;
    const TSharedPtr<PalmWearPaint::FJob, ESPMode::ThreadSafe> Job = Painting;
    const int32 Slot = PaintSlot;
    Painting.Reset();
    PaintSlot = INDEX_NONE;
    if (Job->For != PalmWearPaint::EFor::Street) { CollectClose(*Job, Slot); return; }
    if (!Pieces.IsValidIndex(Slot) || Pieces[Slot].Road != Job->Road) return;
    Maps[Slot] = PalmWaterPaint::Hang(Job->Mips, Job->Size, PF_DXT5, true);
    if (!Maps[Slot]) return;
    if (!Decals[Slot])
    {
        UDecalComponent* const Decal = NewObject<UDecalComponent>(Holder, NAME_None, RF_Transient);
        Decal->SetMobility(EComponentMobility::Movable);
        Decal->SetupAttachment(Holder->GetRootComponent());
        Decal->DecalSize = FVector(10., 100., 100.);
        Decal->SetFadeScreenSize(0.f);
        Decal->SetSortOrder(-13);       // under its own seams from near by, under the map's own puddles, which have -10, and under the water of the rain
        Decal->SetDecalMaterial(Base);
        Decal->SetVisibility(false);
        Decal->RegisterComponent();
        Looks[Slot] = Decal->CreateDynamicMaterialInstance();
        Decals[Slot] = Decal;
        if (!Looks[Slot]) return;
        Looks[Slot]->SetScalarParameterValue(TEXT("Opacity"), -1.f);
        Looks[Slot]->SetScalarParameterValue(TEXT("Roughness"), Rough(WetShown));
        Looks[Slot]->SetScalarParameterValue(TEXT("Normal Intensity"), 0.f);
        Looks[Slot]->SetTextureParameterValue(TEXT("RMA"), Smooth);
        Looks[Slot]->SetTextureParameterValue(TEXT("Normal"), Level);
        Looks[Slot]->SetVectorParameterValue(TEXT("Albedo Color"), Tone(WetShown, PalmCity::Dark(this)));
    }
    if (!Looks[Slot]) return;
    Looks[Slot]->SetTextureParameterValue(TEXT("Base Color"), Maps[Slot]);
    Sheens[Slot] = Job->Sheen.Mips.Num() > 0 ? PalmPicture::Make(Job->Sheen, false) : nullptr;
    Looks[Slot]->SetTextureParameterValue(TEXT("RMA"), Sheens[Slot] ? Sheens[Slot] : Smooth);
    // A decal looks along its X; its picture runs from left to right along its Z and from top to bottom along its Y.
    const PalmMapBeach::FRoadRect& R = PalmMapBeach::RoadRects[Job->Road];
    Decals[Slot]->SetWorldLocationAndRotation(FVector(R.X, R.Y, double(PalmMapBeach::RoadSurfaceZCm) - Under), FRotator(-90., R.yawDeg, 0.));
    Decals[Slot]->SetRelativeScale3D(FVector(Across / 10., R.halfWidth / 100., R.halfLength / 100.));
    Pieces[Slot].Iron = MoveTemp(Job->IronAt);
    Pieces[Slot].Mends = Beside(Job->Road, Job->Mends);
    Pieces[Slot].Seams = Job->Seams;
    Pieces[Slot].Metres = Job->Metres;
    if (Job->bNeedIron)
        for (const auto& Source : Job->IronSizes) IronMaps.Add(PalmPicture::Make(Source, false));
    Pieces[Slot].bPainted = true;
    ++Hung;
    PalmCity::Did(TEXT("road wear"));
    UE_LOG(LogTemp, Display, TEXT("PALM_ROADWEAR hung=%d road=%d lines=%d size=%dx%d took=%.2f away=%.0fm"), Hung, Job->Road, Job->bLines ? 1 : 0, Job->Size.X, Job->Size.Y, Job->Took, Pieces[Slot].Away / 100.f);
}

// Ten metres of a street, or a cover. Whoever drives fast sees neither, so nothing new begins then; what hangs stays.
void UPalmRoadWear::ChooseClose(const FVector& Camera, bool bHurry)
{
    struct FWish { uint32 Key; int32 Road, Part; float Away; };
    TArray<FWish, TInlineAllocator<48>> Wishes[2];
    for (const FPiece& Piece : Pieces)
    {
        if (!Piece.bPainted || !Piece.bWanted || Piece.Away > CoverReach) continue;
        const PalmMapBeach::FRoadRect& R = PalmMapBeach::RoadRects[Piece.Road];
        const FVector Here = FRotator(0., R.yawDeg, 0.).UnrotateVector(Camera - FVector(R.X, R.Y, double(PalmMapBeach::RoadSurfaceZCm)));
        const uint32 Own = uint32(Piece.Road + 1) << 12;
        const float Beside = FMath::Square(FMath::Max(FMath::Abs(float(Here.Y)) - R.halfWidth, 0.f)) + FMath::Square(float(Here.Z));
        const int32 First = FMath::Max(FMath::FloorToInt32((float(Here.X) - TileReach + R.halfLength) / TileLong), 0), Last = FMath::FloorToInt32((FMath::Min(float(Here.X) + TileReach, R.halfLength - 1.f) + R.halfLength) / TileLong);
        for (int32 K = First; K <= Last && (Shown & 6) != 0; ++K)
        {
            const float Along = FMath::Max(FMath::Abs(float(Here.X) - ((K + .5f) * TileLong - R.halfLength)) - .5f * TileLong, 0.f), Away = FMath::Sqrt(Along * Along + Beside);
            if (Away < TileReach) Wishes[0].Add({Own | uint32(K), Piece.Road, K, Away});
        }
        for (int32 K = 0; K < Lids[Piece.Road].Num() && (Shown & 4) != 0; ++K)
        {
            const PalmWearPaint::FLid& Lid = Lids[Piece.Road][K];
            const float Away = float(FVector::Dist(Here, FVector(Lid.L, Lid.W, 0.)));
            if (Away < CoverReach) Wishes[1].Add({Own | uint32(K), Piece.Road, K, Away});
        }
    }
    for (int32 Kind = 1; Kind >= 0; --Kind)
    {
        const int32 First = Kind ? Tiles : 0, Room = Kind ? Covers : Tiles;
        Wishes[Kind].Sort([](const FWish& A, const FWish& B) { return A.Away < B.Away; });
        if (Wishes[Kind].Num() > Room) Wishes[Kind].SetNum(Room);
        for (int32 I = First; I < First + Room; ++I)
        {
            FClose& Close = Closes[I];
            const FWish* const Mine = Close.Key ? Wishes[Kind].FindByPredicate([&Close](const FWish& Wish) { return Wish.Key == Close.Key; }) : nullptr;
            Close.bWanted = Mine != nullptr;
            if (Mine) Close.Away = Mine->Away;
        }
        for (const FWish& Wish : Wishes[Kind])
        {
            if (Painting || bHurry) break;
            int32 Slot = INDEX_NONE;
            bool bThere = false;
            for (int32 I = First; I < First + Room; ++I)
            {
                bThere |= Closes[I].Key == Wish.Key;
                if (!Closes[I].bWanted && Closes[I].Show <= 0.f && (Slot == INDEX_NONE || Closes[I].Key == 0)) Slot = I;
            }
            if (bThere || Slot == INDEX_NONE) continue;
            const PalmMapBeach::FRoadRect& R = PalmMapBeach::RoadRects[Wish.Road];
            const TSharedRef<PalmWearPaint::FJob, ESPMode::ThreadSafe> Job = MakeShared<PalmWearPaint::FJob, ESPMode::ThreadSafe>();
            Job->For = Kind ? PalmWearPaint::EFor::Lid : PalmWearPaint::EFor::Tile;
            Job->Which = Shown;
            Job->Key = Wish.Key;
            Job->Road = Wish.Road;
            if (Kind) Job->Lids.Add(Lids[Wish.Road][Wish.Part]);
            else
            {
                Job->Runs = RunsOn(R, &Job->Seed);
                Job->HalfLong = R.halfLength;
                Job->HalfWide = R.halfWidth;
                Job->Left = Wish.Part * TileLong - R.halfLength;
                Job->Long = TileLong;
                Job->Size = FIntPoint(1024, FMath::Clamp(int32(FMath::RoundUpToPowerOfTwo(uint32(2.f * R.halfWidth))), 512, 2048));
                if (Shown & 4) Job->Lids = Lids[Wish.Road];
            }
            Closes[Slot] = FClose();
            Closes[Slot].Key = Wish.Key;
            Closes[Slot].Away = Wish.Away;
            Closes[Slot].bWanted = true;
            if (CloseDecals[Slot]) CloseDecals[Slot]->SetVisibility(false);
            Painting = Job;
            PaintSlot = Slot;
            UE::Tasks::Launch(UE_SOURCE_LOCATION, [Job] { PalmWearPaint::Paint(*Job); Job->bDone = true; }, UE::Tasks::ETaskPriority::BackgroundLow);
        }
    }
}

void UPalmRoadWear::CollectClose(PalmWearPaint::FJob& Job, int32 Slot)
{
    if (!Closes.IsValidIndex(Slot) || Closes[Slot].Key != Job.Key) return;
    FClose& Close = Closes[Slot];
    NextChoice = 0.f;       // the next one at once
    const bool bLid = Job.For == PalmWearPaint::EFor::Lid;
    Close.bPainted = true;
    Close.bEmpty = Job.bEmpty;
    for (int32 K = 0; K < Maps3; ++K) CloseMaps[Slot * Maps3 + K] = nullptr;
    if (Close.bEmpty) return;
    UTexture2D* const Map = PalmWaterPaint::Hang(Job.Mips, Job.Size, PF_DXT5, true);
    UTexture2D* const Relief = bLid ? PalmPicture::Make(Job.Relief, false) : Level.Get();
    UTexture2D* const Sheen = bLid ? PalmPicture::Make(Job.Sheen, false) : Smooth.Get();
    if (!Map || !Relief || !Sheen) { Close.bEmpty = true; return; }
    CloseMaps[Slot * Maps3] = Map;
    CloseMaps[Slot * Maps3 + 1] = Relief;
    CloseMaps[Slot * Maps3 + 2] = Sheen;
    if (!CloseDecals[Slot])
    {
        UDecalComponent* const Decal = NewObject<UDecalComponent>(Holder, NAME_None, RF_Transient);
        Decal->SetMobility(EComponentMobility::Movable);
        Decal->SetupAttachment(Holder->GetRootComponent());
        Decal->DecalSize = FVector(10., 100., 100.);
        Decal->SetFadeScreenSize(0.f);
        Decal->SetSortOrder(bLid ? -11 : -12);      // the seams over the street, the iron over the seams, the puddles over all of it
        Decal->SetDecalMaterial(Base);
        Decal->SetVisibility(false);
        Decal->RegisterComponent();
        CloseLooks[Slot] = Decal->CreateDynamicMaterialInstance();
        CloseDecals[Slot] = Decal;
    }
    UMaterialInstanceDynamic* const Look = CloseLooks[Slot];
    if (!Look) { Close.bEmpty = true; return; }
    Look->SetScalarParameterValue(TEXT("Opacity"), -1.f);
    Look->SetScalarParameterValue(TEXT("Roughness"), bLid ? Iron(WetShown) : Rough(WetShown));
    Look->SetScalarParameterValue(TEXT("Normal Intensity"), bLid ? .9f : 0.f);
    Look->SetTextureParameterValue(TEXT("Base Color"), Map);
    Look->SetTextureParameterValue(TEXT("Normal"), Relief);
    Look->SetTextureParameterValue(TEXT("RMA"), Sheen);
    Look->SetVectorParameterValue(TEXT("Albedo Color"), Tone(WetShown, PalmCity::Dark(this)));
    const PalmMapBeach::FRoadRect& R = PalmMapBeach::RoadRects[Job.Road];
    const float L = bLid ? Job.Lids[0].L : Job.Left + .5f * Job.Long, W = bLid ? Job.Lids[0].W : 0.f;
    CloseDecals[Slot]->SetWorldLocationAndRotation(FVector(R.X, R.Y, double(PalmMapBeach::RoadSurfaceZCm) - Under) + FRotator(0., R.yawDeg, 0.).RotateVector(FVector(L, W, 0.)), FRotator(-90., R.yawDeg, 0.));
    CloseDecals[Slot]->SetRelativeScale3D(bLid ? FVector(Across / 10., Job.Lids[0].Reach() / 100., Job.Lids[0].Reach() / 100.) : FVector(Across / 10., R.halfWidth / 100., .5 * Job.Long / 100.));
}

void UPalmRoadWear::Afresh(int32 Which)
{
    const bool bFirst = Shown < 0;
    Shown = Which;
    bSaid = false;
    if (bFirst) return;
    Painting.Reset();       // whoever paints keeps what he paints on until he is done
    PaintSlot = INDEX_NONE;
    for (FPiece& Piece : Pieces) Piece = FPiece();
    for (FClose& Close : Closes) Close = FClose();
    for (UDecalComponent* const Decal : Decals) if (IsValid(Decal)) Decal->SetVisibility(false);
    for (UDecalComponent* const Decal : CloseDecals) if (IsValid(Decal)) Decal->SetVisibility(false);
    for (UDecalComponent* const Part : Metal) if (IsValid(Part)) Part->SetVisibility(false);
    for (UDecalComponent* const Part : Buried) if (IsValid(Part)) Part->SetVisibility(false);
}

FString UPalmRoadWear::NextCover() const
{
    double Best = 1.e18;
    FVector Where = FVector::ZeroVector;
    for (int32 I = 0; I < Lids.Num(); ++I)
        for (const PalmWearPaint::FLid& Lid : Lids[I])
        {
            const PalmMapBeach::FRoadRect& R = PalmMapBeach::RoadRects[I];
            const FVector At = FVector(R.X, R.Y, double(PalmMapBeach::RoadSurfaceZCm)) + FRotator(0., R.yawDeg, 0.).RotateVector(FVector(Lid.L, Lid.W, 0.));
            if (const double Away = FVector::DistSquared(At, LastEye); Away < Best) { Best = Away; Where = At; }
        }
    return Best < 1.e17 ? FString::Printf(TEXT("%.0f,%.0f,%.0f"), Where.X, Where.Y, Where.Z) : FString(TEXT("none"));
}

// Once all that is wanted hangs.
void UPalmRoadWear::Say()
{
    if (bSaid || Painting) return;
    int32 Up = 0, Seams = 0, Covered = 0, Near[2] = {};
    float Metres = 0.f;
    for (const FPiece& Piece : Pieces)
    {
        if (!Piece.bWanted) continue;
        if (!Piece.bPainted) return;
        ++Up;
        Seams += Piece.Seams;
        Covered += Shown & 4 ? Lids[Piece.Road].Num() : 0;
        Metres += Piece.Metres;
    }
    for (int32 I = 0; I < Closes.Num(); ++I) if (Closes[I].bWanted) { if (!Closes[I].bPainted) return; Near[I < Tiles ? 0 : 1] += Closes[I].bEmpty ? 0 : 1; }
    if (Up < 1 || (Shown != 0 && Near[0] + Near[1] < 1)) return;
    bSaid = true;
    UE_LOG(LogTemp, Display, TEXT("PALM_ROADDETAIL which=%d streets=%d tracks=%.0fm seams=%d covers=%d near_tiles=%d near_covers=%d next_cover=%s"), Shown, Up, Metres, Seams, Covered, Near[0], Near[1], *NextCover());
}

// Far away the street atlas is enough. Share a small pool for close
// inserts across all roads and keep it between the asphalt and puddles.
void UPalmRoadWear::Detail(const FVector& Camera)
{
    if (IronMaps.Num() != 4) return;
    struct FInsert { FVector At; float Yaw, Fade; int32 Kind; double Distance; };
    TArray<FInsert,TInlineAllocator<24>> NearEye;
    for (const FPiece& Piece : Pieces)
    {
        if (!Piece.bPainted || Piece.Show < .1f || Piece.Away > 4600.f) continue;
        const auto& R = PalmMapBeach::RoadRects[Piece.Road];
        const FRotator Turn(0.,R.yawDeg,0.);
        const FVector Center(R.X,R.Y,double(PalmMapBeach::RoadSurfaceZCm) - Under);
        for (const FVector3f& Mark : Piece.Iron)
        {
            const FVector At = Center + Turn.RotateVector(FVector(Mark.X,Mark.Y,0.));
            const double Distance = FVector::DistSquared(At,Camera);
            if (Distance < 4600.*4600.) NearEye.Add({At,float(R.yawDeg),Piece.Show,int32(Mark.Z),Distance});
        }
    }
    NearEye.Sort([](const FInsert& A, const FInsert& B) { return A.Distance < B.Distance; });
    const int32 Count = FMath::Min(12,NearEye.Num());
    while (Metal.Num() < Count)
    {
        UDecalComponent* Part = NewObject<UDecalComponent>(Holder, NAME_None, RF_Transient);
        Part->SetMobility(EComponentMobility::Movable);
        Part->SetupAttachment(Holder->GetRootComponent());
        Part->DecalSize = FVector(10.,100.,100.);
        Part->SetFadeScreenSize(0.f);
        Part->SetSortOrder(-11);
        Part->SetDecalMaterial(Base);
        Part->SetVisibility(false);
        Part->RegisterComponent();
        Metal.Add(Part);
        MetalLooks.Add(Part->CreateDynamicMaterialInstance());
    }
    for (int32 I = 0; I < Metal.Num(); ++I)
    {
        UDecalComponent* Part = Metal[I];
        UMaterialInstanceDynamic* Look = MetalLooks[I];
        if (!Look || I >= Count) { Part->SetVisibility(false); continue; }
        const FInsert& Item = NearEye[I];
        const int32 K = Item.Kind * 2;
        if (!IronMaps[K] || !IronMaps[K+1]) { Part->SetVisibility(false); continue; }
        Part->SetWorldLocationAndRotation(Item.At,FRotator(-90.,Item.Yaw,0.));
        Part->SetRelativeScale3D(Item.Kind ? FVector(Across / 10.,.48,.48) : FVector(Across / 10.,.3,.6));
        const float Fade = Item.Fade * (1.f - FMath::SmoothStep(2700.f,4600.f,float(FMath::Sqrt(Item.Distance))));
        Look->SetScalarParameterValue(TEXT("Opacity"),2.f * Fade - 1.f);
        Look->SetScalarParameterValue(TEXT("Roughness"),FMath::Lerp(.65f,.36f,WetShown));
        Look->SetScalarParameterValue(TEXT("Normal Intensity"),.78f);
        Look->SetTextureParameterValue(TEXT("RMA"),Smooth);
        Look->SetTextureParameterValue(TEXT("Normal"),IronMaps[K+1]);
        Look->SetTextureParameterValue(TEXT("Base Color"),IronMaps[K]);
        Look->SetVectorParameterValue(TEXT("Albedo Color"),Tone(WetShown,PalmCity::Dark(this)));
        Part->SetVisibility(true);
    }
}

// The newer asphalt covers two thirds of what is under it. Dry, a third of an old crack is a faint line; wet, its slopes still mirror the sky, and the patch looked cracked
// itself. So in the rain a plain even piece lies between the road and its stones, just as large as the patch. As light as the road is, so that nothing gets darker.
void UPalmRoadWear::Bury(const FVector& Camera, float Wet)
{
    constexpr int32 Room = 16;         // eleven patches at the most lie so near by, and one with a line on it is in two or more
    constexpr float NearBy = 2400.f, Gone = 3800.f;
    const float Much = CVarBuried.GetValueOnGameThread() != 0 && Shown > 0 ? FMath::SmoothStep(.05f, .45f, Wet) : 0.f;
    struct FWish { FVector At; float Yaw, HalfLong, HalfWide, Away, Fade, Light; int32 Round; };
    TArray<FWish, TInlineAllocator<32>> Wishes;
    for (const FPiece& Piece : Pieces)
    {
        if (Much <= 0.f) break;
        if (!Piece.bPainted || Piece.Show <= 0.f || Piece.Away > Gone) continue;
        const PalmMapBeach::FRoadRect& R = PalmMapBeach::RoadRects[Piece.Road];
        const FRotator Turn(0., R.yawDeg, 0.);
        const FVector Middle(R.X, R.Y, double(PalmMapBeach::RoadSurfaceZCm)), Here = Turn.UnrotateVector(Camera - Middle);
        const auto Wish = [&](float L, float W, float HalfLong, float HalfWide, float Lean, bool bRound)
        {
            const double Dl = FMath::Max(FMath::Abs(Here.X - L) - HalfLong, 0.), Dw = FMath::Max(FMath::Abs(Here.Y - W) - HalfWide, 0.);
            const float Away = float(FMath::Sqrt(Dl * Dl + Dw * Dw + Here.Z * Here.Z));
            if (Away >= Gone) return;
            // Not brighter by day as the paint is: the road beside it is not either. One kind of road gets darker by itself when it is wet.
            const FVector At = Middle + Turn.RotateVector(FVector(L, W, -Under));
            const bool bDarker = Darker.ContainsByPredicate([&At](const FFlat& Road)
            {
                const FVector2D In = (FVector2D(At) - Road.At).GetRotated(-Road.Yaw);
                return FMath::Abs(In.X) < Road.Half.X && FMath::Abs(In.Y) < Road.Half.Y;
            });
            Wishes.Add({At, R.yawDeg + FMath::RadiansToDegrees(Lean), HalfLong, HalfWide, Away,
                Much * FMath::SmoothStep(0.f, 1.f, Piece.Show) * (1.f - FMath::SmoothStep(NearBy, Gone, Away)), bDarker ? FMath::Lerp(1.f, .62f, Wet) : 1.f, bRound ? 1 : 0});
        };
        for (const FVector4f& Mend : Piece.Mends) Wish(Mend.X, Mend.Y, Mend.Z, Mend.W, 0.f, false);
        if (Shown & 4) for (const PalmWearPaint::FLid& Lid : Lids[Piece.Road]) Wish(Lid.L, Lid.W, Lid.Skirt, Lid.Skirt, Lid.Lean, !Lid.bSquare);
    }
    Wishes.Sort([](const FWish& A, const FWish& B) { return A.Away < B.Away; });
    if (Wishes.Num() > Room) Wishes.SetNum(Room);
    for (int32 Round = BuriedMaps.Num(); Round < 2 && Wishes.Num() > 0; ++Round)
    {
        constexpr int32 N = 64;
        TArray<FVector4f> Ink;
        Ink.SetNumUninitialized(N * N);
        for (int32 I = 0; I < N * N; ++I)
        {
            const float Out = FMath::Sqrt(FMath::Square(I % N + .5f - N / 2) + FMath::Square(I / N + .5f - N / 2)) - N / 2;
            const float A = .96f * (Round ? FMath::Clamp(.5f - Out, 0.f, 1.f) : 1.f);
            Ink[I] = FVector4f(.050f * A, .050f * A, .052f * A, A);
        }
        TArray<TArray<uint8>> Mips;
        PalmWearPaint::Pack(FIntPoint(N, N), MoveTemp(Ink), Mips, true);
        BuriedMaps.Add(PalmWaterPaint::Hang(Mips, FIntPoint(N, N), PF_DXT5, true));
    }
    while (Buried.Num() < Wishes.Num())
    {
        UDecalComponent* const Part = NewObject<UDecalComponent>(Holder, NAME_None, RF_Transient);
        Part->SetMobility(EComponentMobility::Movable);
        Part->SetupAttachment(Holder->GetRootComponent());
        Part->DecalSize = FVector(10., 100., 100.);
        Part->SetFadeScreenSize(0.f);
        Part->SetSortOrder(-16);        // over the road of the map, under the stones in it, which have -15
        Part->SetDecalMaterial(Base);
        Part->SetVisibility(false);
        Part->RegisterComponent();
        Buried.Add(Part);
        UMaterialInstanceDynamic* const Look = Part->CreateDynamicMaterialInstance();
        BuriedLooks.Add(Look);
        if (!Look) continue;
        Look->SetScalarParameterValue(TEXT("Opacity"), -1.f);
        Look->SetScalarParameterValue(TEXT("Normal Intensity"), 0.f);
        Look->SetTextureParameterValue(TEXT("Normal"), Level);
        Look->SetTextureParameterValue(TEXT("RMA"), Smooth);
    }
    for (int32 I = 0; I < Buried.Num(); ++I)
    {
        UMaterialInstanceDynamic* const Look = BuriedLooks[I];
        if (I >= Wishes.Num() || !Look || !BuriedMaps[Wishes[I].Round]) { Buried[I]->SetVisibility(false); continue; }
        const FWish& Wish = Wishes[I];
        Buried[I]->SetWorldLocationAndRotation(Wish.At, FRotator(-90., Wish.Yaw, 0.));
        Buried[I]->SetRelativeScale3D(FVector(Across / 10., Wish.HalfWide / 100., Wish.HalfLong / 100.));
        Look->SetTextureParameterValue(TEXT("Base Color"), BuriedMaps[Wish.Round]);
        Look->SetScalarParameterValue(TEXT("Roughness"), Rough(Wet));
        Look->SetScalarParameterValue(TEXT("Opacity"), 2.f * Wish.Fade - 1.f);
        Look->SetVectorParameterValue(TEXT("Albedo Color"), FLinearColor::White * Wish.Light);
        Buried[I]->SetVisibility(Wish.Fade > 0.f);
    }
}

int32 UPalmRoadWear::Newer(TArray<FNewer>& Out) const
{
    Out.Reset();
    if (!bOn || Shown <= 0 || CVarBuried.GetValueOnGameThread() == 0) return INDEX_NONE;
    for (const FPiece& Piece : Pieces)
    {
        if (!Piece.bPainted || !PalmMapBeach::RoadRectCount) continue;
        const PalmMapBeach::FRoadRect& R = PalmMapBeach::RoadRects[Piece.Road];
        const auto Add = [&Out, &R](float L, float W, float HalfLong, float HalfWide, float Lean, bool bRound)
        {
            Out.Add({FVector2D(R.X, R.Y) + FVector2D(L, W).GetRotated(R.yawDeg), R.yawDeg + FMath::RadiansToDegrees(Lean), HalfLong, HalfWide, bRound});
        };
        for (const FVector4f& Mend : Piece.Mends) Add(Mend.X, Mend.Y, Mend.Z, Mend.W, 0.f, false);
        if (Shown & 4) for (const PalmWearPaint::FLid& Lid : Lids[Piece.Road]) Add(Lid.L, Lid.W, Lid.Skirt, Lid.Skirt, Lid.Lean, !Lid.bSquare);
    }
    return Hung;
}

void UPalmRoadWear::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UWorld* const World = GetWorld();
    if (CVarRoadWear.GetValueOnGameThread() == 0) { Clear(TEXT("palm.RoadWear 0")); return; }
    if (bMissing || !PalmMap::Of(World).bLanes || !Black.Look(World) || !Black.bGround) return;
    const APlayerController* const PC = World->GetFirstPlayerController();
    if (!PC || !PC->PlayerCameraManager || !Begin(*World)) return;
    bOn = true;
    if (const int32 Which = Wanted(); Which != Shown) Afresh(Which);
    Collect();
    NextChoice -= DeltaSeconds;
    if (NextChoice <= 0.f || Black.bNow)
    {
        NextChoice = .3f;
        Detail(PC->PlayerCameraManager->GetCameraLocation());
        // First the street one stands on, then what is seen from near by, then the others. A jump is a cut, not a drive.
        const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
        const double Now = World->GetRealTimeSeconds(), Went = FVector::Dist(Eye, LastEye);
        const bool bLate = PalmCity::Now(World).Late > .2f && !Black.bNow, bHurry = bLate || (Now > LastTime && Went < 4000. && Went > 1500. * (Now - LastTime));
        LastEye = Eye;
        LastTime = Now;
        Choose(Eye, bLate, 3000.f);
        ChooseClose(Eye, bHurry);
        Choose(Eye, bLate, RoadReach);
        Say();
        for (int32 I = 0; I < CloseLooks.Num(); ++I) if (UMaterialInstanceDynamic* const Look = CloseLooks[I])
        {
            Look->SetVectorParameterValue(TEXT("Albedo Color"), Tone(WetShown, PalmCity::Dark(World)));
            Look->SetScalarParameterValue(TEXT("Roughness"), I < Tiles ? Rough(WetShown) : Iron(WetShown));
        }
        for (UMaterialInstanceDynamic* const Look : Looks) if (Look) Look->SetVectorParameterValue(TEXT("Albedo Color"), Tone(WetShown, PalmCity::Dark(World)));
    }
    if (const float Wet = FMath::Clamp(PalmCity::Now(World).Wet, 0.f, 1.f); FMath::Abs(Wet - WetShown) > .05f || (Wet <= 0.f && WetShown > 0.f))
    {
        WetShown = Wet;
        for (UMaterialInstanceDynamic* const Look : Looks) if (Look) Look->SetScalarParameterValue(TEXT("Roughness"), Rough(Wet));
    }
    for (int32 I = 0; I < Pieces.Num(); ++I)
    {
        FPiece& Piece = Pieces[I];
        if (!Piece.bPainted || !Decals[I] || !Looks[I]) continue;
        Piece.Show = Black.bNow ? (Piece.bWanted ? 1.f : 0.f) : FMath::FInterpConstantTo(Piece.Show, Piece.bWanted ? 1.f : 0.f, DeltaSeconds, 1.f);
        const float Goal = FMath::Lerp(-1.f, 1.f, FMath::SmoothStep(0.f, 1.f, Piece.Show));     // the material's cover is a * (1 + Opacity - a)
        if (FMath::Abs(Goal - Piece.Set) > .02f || (Goal != Piece.Set && FMath::Abs(Goal) >= 1.f)) { Piece.Set = Goal; Looks[I]->SetScalarParameterValue(TEXT("Opacity"), Goal); }
        Decals[I]->SetVisibility(Piece.Show > 0.f);
    }
    Bury(PC->PlayerCameraManager->GetCameraLocation(), FMath::Clamp(PalmCity::Now(World).Wet, 0.f, 1.f));        // every frame: whoever drives fast is there in three
    for (int32 I = 0; I < Closes.Num(); ++I)
    {
        FClose& Close = Closes[I];
        if (!Close.bPainted || Close.bEmpty || !CloseDecals[I] || !CloseLooks[I]) { if (!Close.bWanted) Close.Show = 0.f; continue; }
        Close.Show = Black.bNow ? (Close.bWanted ? 1.f : 0.f) : FMath::FInterpConstantTo(Close.Show, Close.bWanted ? 1.f : 0.f, DeltaSeconds, 1.5f);
        const float Far = I < Tiles ? 1.f - FMath::SmoothStep(.55f * TileReach, TileReach, Close.Away) : 1.f - FMath::SmoothStep(.6f * CoverReach, CoverReach, Close.Away);
        const float Goal = FMath::Lerp(-1.f, 1.f, FMath::SmoothStep(0.f, 1.f, Close.Show) * Far);
        if (FMath::Abs(Goal - Close.Set) > .02f || (Goal != Close.Set && FMath::Abs(Goal) >= 1.f)) { Close.Set = Goal; CloseLooks[I]->SetScalarParameterValue(TEXT("Opacity"), Goal); }
        CloseDecals[I]->SetVisibility(Goal > -1.f);
    }
}

FString UPalmRoadWear::Status() const
{
    int32 Up = 0, Lines = 0;
    for (const FPiece& Piece : Pieces) if (Piece.bPainted && Piece.Show > 0.f) { ++Up; Lines += !Lined[Piece.Road] ? 1 : 0; }
    int32 Near[2] = {}, Seams = 0, Covered = 0;
    float Metres = 0.f;
    for (const FPiece& Piece : Pieces) if (Piece.bPainted && Piece.Show > 0.f) { Seams += Piece.Seams; Covered += Shown & 4 ? Lids[Piece.Road].Num() : 0; Metres += Piece.Metres; }
    for (int32 I = 0; I < Closes.Num(); ++I) Near[I < Tiles ? 0 : 1] += Closes[I].bPainted && !Closes[I].bEmpty && Closes[I].Show > 0.f ? 1 : 0;
    return FString::Printf(TEXT("on=%d up=%d with_lines=%d hung=%d painting=%d metal_pool=%d which=%d tracks=%.0fm seams=%d covers=%d near_tiles=%d near_covers=%d next_cover=%s"), bOn ? 1 : 0, Up, Lines, Hung, Painting ? 1 : 0, Metal.Num(),
        Shown, Metres, Seams, Covered, Near[0], Near[1], *NextCover());
}
