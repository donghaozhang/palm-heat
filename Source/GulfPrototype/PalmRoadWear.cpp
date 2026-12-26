#include "PalmRoadWear.h"

#include "PalmCityState.h"
#include "PalmMap.h"
#include "PalmMapBeach_Lanes.inl"
#include "PalmStreetWater.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DecalComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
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

constexpr float RoadReach = 24000.f;                    // from the camera to the piece
constexpr float Across = 5.f, Under = 1.5f;             // half as high as the box is, and how far below the road its middle lies: what stands on the road stays clean
// As rough as the asphalt round it. Smoother, as tar and oil are, they threw the low sky at whoever looks along the road, and dark seams were white scribbles.
constexpr float Grain = .82f;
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
    Decals.Reset(); Decals.SetNum(Kept);
    Looks.Reset(); Looks.SetNum(Kept);
    Maps.Reset(); Maps.SetNum(Kept);
    Pieces.Reset(); Pieces.SetNum(Kept);
    FindLines(World);
    Driven.Init(false, PalmMapBeach::RoadRectCount);
    int32 Roads = 0, Bare = 0;
    for (int32 I = 0; I < PalmMapBeach::RoadRectCount; ++I)
    {
        Driven[I] = RunsOn(PalmMapBeach::RoadRects[I]).Num() > 0;
        Roads += Driven[I] ? 1 : 0;
        Bare += Driven[I] && !Lined[I] ? 1 : 0;
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_ROADWEAR begins roads=%d without_lines=%d"), Roads, Bare);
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

// From this frame on nothing of it is drawn. What is painted is kept: switched on again it is there at once, and not one street after the other.
void UPalmRoadWear::Clear(const TCHAR* Why)
{
    if (!bOn) return;
    bOn = false;
    for (UDecalComponent* Part : Metal) if (IsValid(Part)) Part->SetVisibility(false);
    for (UDecalComponent* const Decal : Decals) if (IsValid(Decal)) Decal->SetVisibility(false);
    UE_LOG(LogTemp, Display, TEXT("PALM_ROADWEAR off: %s, hung=%d"), Why, Hung);
}

// When frames run late nothing new begins far away. What hangs stays: a street that loses its lines and gets them back would be worse than the time it costs.
void UPalmRoadWear::Choose(const FVector& Camera, bool bLate)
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
        if (bLate && Wish.Away > 5000.f) return;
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
        Decal->SetSortOrder(-12);       // under the map's own puddles, which have -10, and under the water of the rain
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
    // A decal looks along its X; its picture runs from left to right along its Z and from top to bottom along its Y.
    const PalmMapBeach::FRoadRect& R = PalmMapBeach::RoadRects[Job->Road];
    Decals[Slot]->SetWorldLocationAndRotation(FVector(R.X, R.Y, double(PalmMapBeach::RoadSurfaceZCm) - Under), FRotator(-90., R.yawDeg, 0.));
    Decals[Slot]->SetRelativeScale3D(FVector(Across / 10., R.halfWidth / 100., R.halfLength / 100.));
    Pieces[Slot].Iron = MoveTemp(Job->IronAt);
    if (Job->bNeedIron)
        for (const auto& Source : Job->IronSizes) IronMaps.Add(PalmPicture::Make(Source, false));
    Pieces[Slot].bPainted = true;
    ++Hung;
    PalmCity::Did(TEXT("road wear"));
    UE_LOG(LogTemp, Display, TEXT("PALM_ROADWEAR hung=%d road=%d lines=%d size=%dx%d took=%.2f away=%.0fm"), Hung, Job->Road, Job->bLines ? 1 : 0, Job->Size.X, Job->Size.Y, Job->Took, Pieces[Slot].Away / 100.f);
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

void UPalmRoadWear::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UWorld* const World = GetWorld();
    if (CVarRoadWear.GetValueOnGameThread() == 0) { Clear(TEXT("palm.RoadWear 0")); return; }
    if (bMissing || !PalmMap::Of(World).bLanes || !Black.Look(World) || !Black.bGround) return;
    const APlayerController* const PC = World->GetFirstPlayerController();
    if (!PC || !PC->PlayerCameraManager || !Begin(*World)) return;
    bOn = true;
    Collect();
    NextChoice -= DeltaSeconds;
    if (NextChoice <= 0.f || Black.bNow)
    {
        NextChoice = .3f;
        Detail(PC->PlayerCameraManager->GetCameraLocation());
        Choose(PC->PlayerCameraManager->GetCameraLocation(), PalmCity::Now(World).Late > .2f && !Black.bNow);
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
}

FString UPalmRoadWear::Status() const
{
    int32 Up = 0, Lines = 0;
    for (const FPiece& Piece : Pieces) if (Piece.bPainted && Piece.Show > 0.f) { ++Up; Lines += !Lined[Piece.Road] ? 1 : 0; }
    return FString::Printf(TEXT("on=%d up=%d with_lines=%d hung=%d painting=%d metal_pool=%d"), bOn ? 1 : 0, Up, Lines, Hung, Painting ? 1 : 0, Metal.Num());
}
