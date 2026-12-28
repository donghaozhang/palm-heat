#include "PalmRoadDetail.h"

#include "PalmCityState.h"
#include "PalmMap.h"
#include "PalmMapBeach_Lanes.inl"
#include "PalmStreetWater.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DecalComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/HitResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/Paths.h"
#include "Tasks/Task.h"
#include "UObject/UObjectIterator.h"

namespace
{
TAutoConsoleVariable<int32> CVarRoadDetail(TEXT("palm.RoadDetail"), 1,
    TEXT("1 = close to the camera the asphalt has stones, patches and cracks, the kerb is chipped and dirty, sand and grass creep over the edge of the pavement. 0 = none of it."));
TAutoConsoleVariable<int32> CVarRoadDetailParts(TEXT("palm.RoadDetail.Parts"), 31,
    TEXT("Which of it, added up: 1 stones in the asphalt, 2 patches, cracks and oil, 4 kerbs and gutters, 8 the edge of a lawn, 16 deeper joints in the pavement."));

const TCHAR* const Names[] = {TEXT("Road_Grain"), TEXT("Road_Mark0"), TEXT("Road_Mark1"), TEXT("Road_Mark2"), TEXT("Road_Mark3"), TEXT("Road_Kerb0"), TEXT("Road_Kerb1"), TEXT("Road_Verge")};
constexpr int32 GrainAt = 0, MarkAt = 1, KerbAt = 5, VergeAt = 7;
constexpr int32 Room[] = {4, 38, 34, 16};               // decals for each part
constexpr int32 Order[] = {-15, -14, -9, -8};           // the wear of the road has -13 to -11, the map's puddles -10, the water of the rain more than any of these
constexpr double Reach[] = {5400., 4600., 5600., 5000.}, Full[] = {0., 2900., 3800., 3300.};
constexpr double GrainTile = 200., MarkCell = 900., MarkLong = 256., MarkWide = 128.;
// As road.py has them: the picture of a kerb looks down and so much toward the pavement, and runs from behind the stone to a hand beyond the gutter.
constexpr double KerbTilt = 35., KerbFrom = -2., KerbWide = 68., VergeWide = 100.;
constexpr float Deep = 1.65f;                           // the joints of the pavement
constexpr float Dry = .86f;

float Rough(float Wet) { return FMath::Lerp(Dry, .45f, Wet); }
FLinearColor Tone(float Wet, float Dark) { return FLinearColor::White * FMath::Lerp(1.f, FMath::Lerp(1.4f, .8f, Dark), Wet); }       // as the wear of the road has it

uint32 Mix(uint32 A, uint32 B) { uint32 H = A * 0x9E3779B1u ^ (B + 0x7F4A7C15u) * 0x85EBCA6Bu; H ^= H >> 15; H *= 0xC2B2AE35u; return H ^ (H >> 13); }
float Lot(uint32& H) { H = Mix(H, 0x51ED270Bu); return float(H & 0xFFFFFF) / float(0x1000000); }

bool ReadNormal(const TCHAR* Name, TArray<FColor>& Dots, int32& W, int32& H)
{
    const FString Path = FPaths::ProjectDir() / TEXT("Resources/PalmDetail/Coast") / Name + FString(TEXT("_nor_dx.jpg"));
    FImage Image;
    if (!FPaths::FileExists(Path) || !FImageUtils::LoadImage(*Path, Image)) return false;
    if (Image.Format != ERawImageFormat::BGRA8) Image.ChangeFormat(ERawImageFormat::BGRA8, Image.GammaSpace);
    W = Image.SizeX;
    H = Image.SizeY;
    const TArrayView64<FColor> All = Image.AsBGRA8();
    if (W < 1 || H < 1 || All.Num() < int64(W) * H) return false;
    Dots.SetNumUninitialized(W * H);
    FMemory::Memcpy(Dots.GetData(), All.GetData(), SIZE_T(W) * H * sizeof(FColor));
    return true;
}

// A decal looks along its X, its picture runs from left to right along its Z and from top to bottom along its Y.
FTransform Lay(const FVector& Middle, const FVector& Looks, const FVector& Down, double HalfLong, double HalfWide, double HalfDeep)
{
    return FTransform(FRotationMatrix::MakeFromXY(Looks, Down).ToQuat(), Middle, FVector(HalfDeep / 10., HalfWide / 100., HalfLong / 100.));
}

FAutoConsoleCommandWithWorldAndArgs CmdRoadDetailStatus(TEXT("palm.RoadDetail.Status"), TEXT("The road from near by: what is up."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
    {
        const UPalmRoadDetail* const Detail = World ? World->GetSubsystem<UPalmRoadDetail>() : nullptr;
        UE_LOG(LogTemp, Display, TEXT("PALM_ROADDETAIL status %s"), Detail ? *Detail->Status() : TEXT("none"));
    }));
}

float UPalmRoadDetail::Joints() { return CVarRoadDetail.GetValueOnGameThread() != 0 && (CVarRoadDetailParts.GetValueOnGameThread() & 16) != 0 ? Deep : 1.f; }

bool UPalmRoadDetail::Begin(UWorld& World)
{
    if (IsValid(Holder)) return true;
    Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/CityBeachStrip/Materials/Decals/Puddles/MI_RoadPuddle02.MI_RoadPuddle02"));
    Smooth = PalmWaterPaint::Plain(FColor(255, 0, 255));
    Holder = Base && Smooth ? PalmTinyHolder(World) : nullptr;
    if (!Holder)
    {
        bMissing = true;
        UE_LOG(LogTemp, Warning, TEXT("PALM_ROADDETAIL nothing to paint with: the road stays as it is"));
        return false;
    }
    Decals.Reset(); Looks.Reset(); Stones.Reset(); Walks.Reset(); Deeper.Reset();
    WalkAt = 0;
    Colours.Reset(); Colours.SetNum(Pictures);
    Normals.Reset(); Normals.SetNum(Pictures);
    int32 At = 0;
    for (int32 P = 0; P < Parts; ++P)
    {
        Pools[P].First = At;
        Pools[P].Slots.Reset();
        Pools[P].Slots.SetNum(Room[P]);
        At += Room[P];
    }
    Decals.SetNum(At);
    Looks.SetNum(At);
    Files = MakeShared<FFiles, ESPMode::ThreadSafe>();
    UE::Tasks::Launch(UE_SOURCE_LOCATION, [Job = Files]
    {
        const double From = FPlatformTime::Seconds();
        for (int32 I = 0; I < Pictures; ++I)
        {
            TArray<FColor> Dots;
            int32 W = 0, H = 0;
            if (!PalmPicture::Read(Names[I], Dots, W, H)) continue;
            PalmPicture::Shrink(MoveTemp(Dots), W, H, PalmPicture::EUse::Colour, Job->Colour[I]);
            if (!ReadNormal(Names[I], Dots, W, H)) continue;
            PalmPicture::Shrink(MoveTemp(Dots), W, H, PalmPicture::EUse::Data, Job->Normal[I]);
            Job->Has[I] = true;
        }
        Job->Took = float(FPlatformTime::Seconds() - From);
        Job->bDone = true;
    }, UE::Tasks::ETaskPriority::BackgroundLow);
    FindStones(World);
    return true;
}

// One picture a frame goes to the graphics card.
bool UPalmRoadDetail::Load()
{
    if (bReady) return true;
    if (!Files || !Files->bDone) return false;
    for (int32 I = 0; I < Pictures; ++I)
        if (Files->Has[I] && !Colours[I])
        {
            Colours[I] = PalmPicture::Make(Files->Colour[I], I == GrainAt);
            Normals[I] = PalmPicture::Make(Files->Normal[I], I == GrainAt);
            if (!Colours[I] || !Normals[I]) Files->Has[I] = false;
            Files->Colour[I] = PalmPicture::FSizes();
            Files->Normal[I] = PalmPicture::FSizes();
            return false;
        }
    int32 Have = 0;
    for (int32 I = 0; I < Pictures; ++I) Have += Colours[I] && Normals[I] ? 1 : 0;
    UE_LOG(LogTemp, Display, TEXT("PALM_ROADDETAIL pictures=%d of %d read=%.2f stones=%d walks=%d"), Have, Pictures, Files->Took, Stones.Num(), Walks.Num());
    Files.Reset();
    bMissing = Have == 0;
    bReady = true;
    return !bMissing;
}

// The kerbs of the map are pieces of one profile, eight or four metres long, their back at zero and the road where Y is less. They are known by the shape of that box alone,
// about as wide with the gutter as a step is long, with a pavement behind them or without.
void UPalmRoadDetail::FindStones(UWorld& World)
{
    ++Looked;
    TMap<const UStaticMesh*, bool> IsStone;
    TSet<FIntVector> Seen;
    for (const FStone& Stone : Stones) Seen.Add(FIntVector(Stone.At / 40.));
    const auto Note = [&](const FTransform& Where, const FBox& Box)
    {
        const FVector Up = Where.TransformVectorNoScale(FVector::UpVector);
        // Some are shorter or longer than they were made; their decal is as long as they are.
        const FVector Size = Where.GetScale3D().GetAbs();
        if (Up.Z < .995 || FMath::Abs(Size.Y - 1.) > .02 || FMath::Abs(Size.Z - 1.) > .02 || Size.X < .2 || Size.X > 1.5) return;
        FStone Stone;
        Stone.At = Where.TransformPosition(FVector(Box.Min.X * .5, 0., 0.));
        Stone.Road = Where.TransformVector(FVector(0., -1., 0.)).GetSafeNormal2D();
        Stone.Half = float(-Box.Min.X * .5 * Size.X);
        Stone.Back = float(Box.Max.Y);
        bool bThere = false;
        Seen.Add(FIntVector(Stone.At / 40.), &bThere);
        if (!bThere) Stones.Add(Stone);
    };
    for (TObjectIterator<UStaticMeshComponent> It; It; ++It)
    {
        const UStaticMesh* const Mesh = It->GetStaticMesh();
        if (!Mesh || It->GetWorld() != &World) continue;
        const bool* Known = IsStone.Find(Mesh);
        if (!Known)
        {
            const FBox B = Mesh->GetBoundingBox();
            const bool bLong = FMath::Abs(B.Min.X + 800.) < 2. || FMath::Abs(B.Min.X + 400.) < 2.;
            Known = &IsStone.Add(Mesh, bLong && FMath::Abs(B.Max.X) < 2. && B.Min.Y < -54. && B.Min.Y > -66. && B.Min.Z < -20. && B.Min.Z > -28. && FMath::Abs(B.Max.Z) < 2.5 && B.Max.Y < 900.);
        }
        if (!*Known) continue;
        const FBox Box = Mesh->GetBoundingBox();
        if (const UInstancedStaticMeshComponent* const Many = Cast<UInstancedStaticMeshComponent>(*It))
        {
            FTransform Each;
            for (int32 I = 0; I < Many->GetInstanceCount(); ++I) if (Many->GetInstanceTransform(I, Each, true)) Note(Each, Box);
        }
        else Note(It->GetComponentTransform(), Box);
        if (Box.Max.Y < 300.) continue;
        for (int32 Slot = 0; Slot < It->GetNumMaterials(); ++Slot)
        {
            UMaterialInterface* const Was = It->GetMaterial(Slot);
            float Now = 0.f;
            if (!Was || Was->IsA<UMaterialInstanceDynamic>() || !Was->GetScalarParameterValue(FHashedMaterialParameterInfo(FName(TEXT("Normal Intensity"))), Now) || Now > 1.3f) continue;
            TObjectPtr<UMaterialInstanceDynamic>& Ours = Deeper.FindOrAdd(Was);
            if (!Ours && (Ours = UMaterialInstanceDynamic::Create(Was, this)) != nullptr) Ours->SetScalarParameterValue(TEXT("Normal Intensity"), Now * Deep);
            if (Ours) Walks.Add({*It, Slot, Was, Ours});
        }
    }
}

// Where grass or sand, which is the landscape, lies level behind the pavement. Asked once for each piece, when it is near.
bool UPalmRoadDetail::Lawn(FStone& Stone) const
{
    if (Stone.Lawn < 0)
    {
        Stone.Lawn = 0;
        const FVector Behind = Stone.At - Stone.Road * (Stone.Back + 42.);
        FHitResult Hit;
        if (Stone.Back > 300.f && GetWorld()->LineTraceSingleByObjectType(Hit, Behind + FVector(0., 0., 45.), Behind - FVector(0., 0., 30.), FCollisionObjectQueryParams(ECC_WorldStatic)))
            if (const UPrimitiveComponent* const Part = Hit.GetComponent())
                Stone.Lawn = Part->GetClass()->GetName().Contains(TEXT("Landscape")) && FMath::Abs(Hit.ImpactPoint.Z - Stone.At.Z) < 11. ? 1 : 0;
    }
    return Stone.Lawn > 0;
}

void UPalmRoadDetail::Relief(bool bOurs)
{
    if (bRelief != bOurs) { bRelief = bOurs; WalkAt = 0; }
    // All at once behind the black picture, else some at a time.
    for (const int32 Last = Black.bNow || !bOurs ? Walks.Num() : FMath::Min(Walks.Num(), WalkAt + 60); WalkAt < Last; ++WalkAt)
    {
        const FWalk& Walk = Walks[WalkAt];
        UStaticMeshComponent* const Part = Walk.Part.Get();
        if (!Part || !Walk.Was.IsValid() || !Walk.Ours.IsValid()) continue;
        // Whoever has painted it since keeps his paint.
        if (Part->GetMaterial(Walk.Slot) == (bOurs ? Walk.Was.Get() : static_cast<UMaterialInterface*>(Walk.Ours.Get()))) Part->SetMaterial(Walk.Slot, bOurs ? static_cast<UMaterialInterface*>(Walk.Ours.Get()) : Walk.Was.Get());
    }
}

void UPalmRoadDetail::Clear(const TCHAR* Why)
{
    if (!bOn) return;
    bOn = false;
    Show = 0.f;
    Relief(false);
    for (UDecalComponent* const Decal : Decals) if (IsValid(Decal)) Decal->SetVisibility(false);
    for (FPool& Pool : Pools) for (FSlot& Slot : Pool.Slots) Slot = FSlot();
    UE_LOG(LogTemp, Display, TEXT("PALM_ROADDETAIL off: %s, hung=%d"), Why, Hung);
}

// The nearest come first. What hangs already stays in its place, so that a picture moves only when nobody sees it.
void UPalmRoadDetail::Put(EPart Part, TArray<FWish>& Wishes)
{
    FPool& Pool = Pools[Part];
    Wishes.Sort([](const FWish& A, const FWish& B) { return A.Away < B.Away; });
    if (Wishes.Num() > Pool.Slots.Num()) Wishes.SetNum(Pool.Slots.Num());
    for (int32 I = 0; I < Pool.Slots.Num(); ++I)
        if (FSlot& Slot = Pool.Slots[I]; Slot.Key != 0 && !Wishes.ContainsByPredicate([&Slot](const FWish& Wish) { return Wish.Key == Slot.Key; }))
        {
            Slot = FSlot();
            if (Decals[Pool.First + I]) Decals[Pool.First + I]->SetVisibility(false);
        }
    for (const FWish& Wish : Wishes)
    {
        int32 At = Pool.Slots.IndexOfByPredicate([&Wish](const FSlot& Slot) { return Slot.Key == Wish.Key; });
        const bool bNew = At == INDEX_NONE;
        if (bNew) At = Pool.Slots.IndexOfByPredicate([](const FSlot& Slot) { return Slot.Key == 0; });
        if (At == INDEX_NONE) return;
        const int32 I = Pool.First + At;
        if (!Decals[I])
        {
            UDecalComponent* const Decal = NewObject<UDecalComponent>(Holder, NAME_None, RF_Transient);
            Decal->SetMobility(EComponentMobility::Movable);
            Decal->SetupAttachment(Holder->GetRootComponent());
            Decal->DecalSize = FVector(10., 100., 100.);
            Decal->SetFadeScreenSize(0.f);
            Decal->SetSortOrder(Order[Part]);
            Decal->SetDecalMaterial(Base);
            Decal->SetVisibility(false);
            Decal->RegisterComponent();
            Decals[I] = Decal;
            Looks[I] = Decal->CreateDynamicMaterialInstance();
            if (!Looks[I]) return;
            Looks[I]->SetScalarParameterValue(TEXT("Opacity"), -1.f);
            Looks[I]->SetScalarParameterValue(TEXT("Normal Intensity"), 1.f);
            Looks[I]->SetScalarParameterValue(TEXT("Roughness"), Rough(WetShown));
            Looks[I]->SetScalarParameterValue(TEXT("U Offset"), 0.f);
            Looks[I]->SetScalarParameterValue(TEXT("V Offset"), 0.f);
            Looks[I]->SetTextureParameterValue(TEXT("RMA"), Smooth);
            Looks[I]->SetVectorParameterValue(TEXT("Albedo Color"), Tone(WetShown, FMath::Max(DarkShown, 0.f)));
        }
        FSlot& Slot = Pool.Slots[At];
        if (bNew)
        {
            Slot.Key = Wish.Key;
            Looks[I]->SetTextureParameterValue(TEXT("Base Color"), Colours[Wish.Picture]);
            Looks[I]->SetTextureParameterValue(TEXT("Normal"), Normals[Wish.Picture]);
            ++Hung;
        }
        if (bNew || Part == Grain)      // the one that goes along with the camera, by whole tiles
        {
            Looks[I]->SetScalarParameterValue(TEXT("TileU"), Wish.TileU);
            Looks[I]->SetScalarParameterValue(TEXT("TileV"), Wish.TileV);
            if (!Decals[I]->GetComponentTransform().Equals(Wish.Place, .01)) Decals[I]->SetWorldTransform(Wish.Place);
        }
        Slot.Fade = Wish.Fade;
    }
}

void UPalmRoadDetail::Choose(const FVector& Eye)
{
    const int32 Which = CVarRoadDetailParts.GetValueOnGameThread();
    const double RoadZ = double(PalmMapBeach::RoadSurfaceZCm);
    TArray<FWish> Wishes[Parts];
    const auto Fade = [&Eye](EPart Part, const FVector& At, double& Away)
    {
        Away = FVector::Dist(Eye, At);
        return float(1. - FMath::SmoothStep(Full[Part], Reach[Part], Away));
    };
    // From the air none of it is seen.
    for (int32 I = 0; I < PalmMapBeach::RoadRectCount && Eye.Z < RoadZ + 4500.; ++I)
    {
        const PalmMapBeach::FRoadRect& R = PalmMapBeach::RoadRects[I];
        const FRotator Turn(0., R.yawDeg, 0.);
        const FVector Middle(R.X, R.Y, RoadZ), Here = Turn.UnrotateVector(Eye - Middle), Side = Turn.RotateVector(FVector(0., 1., 0.));
        const double Beyond = FMath::Max(FMath::Abs(Here.Y) - R.halfWidth, 0.);
        if (Beyond > Reach[Grain] || FMath::Abs(Here.X) > R.halfLength + Reach[Grain]) continue;
        if ((Which & 1) && Colours[GrainAt])
        {
            const double From = FMath::Max(FMath::FloorToDouble((Here.X - Reach[Grain]) / GrainTile) * GrainTile, -FMath::CeilToDouble(R.halfLength / GrainTile) * GrainTile);
            const double To = FMath::Min(FMath::CeilToDouble((Here.X + Reach[Grain]) / GrainTile) * GrainTile, double(R.halfLength));
            if (To - From > 100.)
            {
                FWish& Wish = Wishes[Grain].AddDefaulted_GetRef();
                Wish.Key = 1u + uint32(I);
                Wish.Picture = GrainAt;
                Wish.Place = Lay(Middle + Turn.RotateVector(FVector(.5 * (From + To), 0., 0.)), FVector::DownVector, Side, .5 * (To - From), R.halfWidth, 6.);
                Wish.TileU = float((To - From) / GrainTile - 1.);
                Wish.TileV = float(2. * R.halfWidth / GrainTile - 1.);
                Wish.Fade = 1.f;
                Wish.Away = Beyond + FMath::Max(FMath::Abs(Here.X) - R.halfLength, 0.);
            }
        }
        if (!(Which & 2)) continue;
        const int32 A = FMath::FloorToInt32((FMath::Max(Here.X - Reach[Marks], -double(R.halfLength)) + 200.) / MarkCell), B = FMath::CeilToInt32((FMath::Min(Here.X + Reach[Marks], double(R.halfLength)) - 200.) / MarkCell);
        for (int32 Cell = A; Cell < B; ++Cell)
            for (int32 K = 0; K < 4; ++K)       // each has its own piece of the cell, so that they do not lie on each other
            {
                uint32 H = Mix(Mix(uint32(I) + 7u, uint32(Cell + 5000)), uint32(K) + 1u);
                const uint32 Key = H | 1u;
                const float Dice = Lot(H);
                if (Dice > .62f) continue;
                // Oil where cars stand along the kerb; what men have mended or frost has broken in the lanes, clear of the lines.
                int32 Kind = Dice < .17f ? 2 : Dice < .31f ? 1 : Dice < .48f ? 3 : 0;
                double W = Kind == 2 ? FMath::Lerp(.70, .82, double(Lot(H))) * R.halfWidth : Kind == 0 ? FMath::Lerp(.24, .46, double(Lot(H))) * R.halfWidth : FMath::Lerp(.15, .86, double(Lot(H))) * R.halfWidth;
                if (Lot(H) < .5f) W = -W;
                const FVector At = Middle + Turn.RotateVector(FVector((Cell + .25 * (K + .35 + .3 * Lot(H))) * MarkCell, W, 0.));
                double Away = 0.;
                const float Now = Fade(Marks, At, Away);
                const float Size = FMath::Lerp(.8f, 1.2f, Lot(H)), Lean = Kind == 0 ? FMath::Lerp(-1.5f, 1.5f, Lot(H)) : Kind == 3 ? (Lot(H) < .4f ? 90.f : 0.f) + FMath::Lerp(-20.f, 20.f, Lot(H)) : 360.f * Lot(H);
                if (Now <= 0.f || !Colours[MarkAt + Kind]) continue;
                FWish& Wish = Wishes[Marks].AddDefaulted_GetRef();
                Wish.Key = Key;
                Wish.Picture = MarkAt + Kind;
                Wish.Place = Lay(At, FVector::DownVector, Side.RotateAngleAxis(Lean, FVector::UpVector), .5 * MarkLong * Size, .5 * MarkWide * Size, 6.);
                Wish.Fade = Now;
                Wish.Away = Away;
            }
    }
    const double Turned = FMath::DegreesToRadians(KerbTilt), Cos = FMath::Cos(Turned), Sin = FMath::Sin(Turned);
    for (int32 I = 0; I < Stones.Num() && (Which & 12); ++I)
    {
        FStone& Stone = Stones[I];
        if (FVector::DistSquared(Eye, Stone.At) > FMath::Square(6500.)) continue;
        double Away = 0.;
        if (const float Now = Fade(Kerbs, Stone.At, Away); Now > 0.f && (Which & 4) && Colours[KerbAt + (I & 1)])
        {
            // Across the picture and along its look, measured from the back edge of the stone.
            const FVector Across = Stone.Road * Cos - FVector(0., 0., Sin), Into = -Stone.Road * Sin - FVector(0., 0., Cos);
            FWish& Wish = Wishes[Kerbs].AddDefaulted_GetRef();
            Wish.Key = 1u + uint32(I);
            Wish.Picture = KerbAt + (I & 1);
            Wish.Place = Lay(Stone.At + Across * (KerbFrom + .5 * KerbWide) - Into * 8.5, Into, Across, Stone.Half, .5 * KerbWide, 16.);
            Wish.TileU = Stone.Half / 400.f - 1.f;
            Wish.Fade = Now;
            Wish.Away = Away;
        }
        if (!(Which & 8) || !Colours[VergeAt] || Stone.Back < 300.f) continue;
        const FVector Rim = Stone.At - Stone.Road * Stone.Back;
        if (const float Now = Fade(Verges, Rim, Away); Now > 0.f && Lawn(Stone))
        {
            FWish& Wish = Wishes[Verges].AddDefaulted_GetRef();
            Wish.Key = 1u + uint32(I);
            Wish.Picture = VergeAt;
            Wish.Place = Lay(Rim, FVector::DownVector, -Stone.Road, Stone.Half, .5 * VergeWide, 16.);
            Wish.TileU = Stone.Half / 400.f - 1.f;
            Wish.Fade = Now;
            Wish.Away = Away;
        }
    }
    for (int32 P = 0; P < Parts; ++P) Put(EPart(P), Wishes[P]);
}

void UPalmRoadDetail::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UWorld* const World = GetWorld();
    if (CVarRoadDetail.GetValueOnGameThread() == 0) { Clear(TEXT("palm.RoadDetail 0")); return; }
    if (bMissing || !PalmMap::Of(World).bLanes || !Black.Look(World) || !Black.bGround) return;
    const APlayerController* const PC = World->GetFirstPlayerController();
    if (!PC || !PC->PlayerCameraManager || !Begin(*World) || !Load()) return;
    bOn = true;
    Show = Black.bNow ? 1.f : FMath::FInterpConstantTo(Show, 1.f, DeltaSeconds, 1.f);
    // A part of the map that came late.
    if ((NextLook += DeltaSeconds) > 12.f && Stones.IsEmpty() && Looked < 4) { NextLook = 0.f; FindStones(*World); }
    NextChoice -= DeltaSeconds;
    if (NextChoice <= 0.f || Black.bNow)
    {
        NextChoice = .2f;
        Relief((CVarRoadDetailParts.GetValueOnGameThread() & 16) != 0);
        const float Wet = FMath::Clamp(PalmCity::Now(World).Wet, 0.f, 1.f), Dark = PalmCity::Dark(World);
        if (FMath::Abs(Wet - WetShown) > .04f || (Wet <= 0.f && WetShown > 0.f) || FMath::Abs(Dark - DarkShown) > .05f)
        {
            WetShown = Wet;
            DarkShown = Dark;
            for (UMaterialInstanceDynamic* const Look : Looks) if (Look)
            {
                Look->SetScalarParameterValue(TEXT("Roughness"), Rough(Wet));
                Look->SetVectorParameterValue(TEXT("Albedo Color"), Tone(Wet, Dark));
            }
        }
        Choose(PC->PlayerCameraManager->GetCameraLocation());
    }
    int32 Up[Parts] = {};
    for (int32 P = 0; P < Parts; ++P)
        for (int32 I = 0; I < Pools[P].Slots.Num(); ++I)
        {
            FSlot& Slot = Pools[P].Slots[I];
            const int32 At = Pools[P].First + I;
            if (Slot.Key == 0 || !Decals[At] || !Looks[At]) continue;
            const float Goal = FMath::Lerp(-1.f, 1.f, Slot.Fade * Show);        // the material's cover is a * (1 + Opacity - a)
            if (FMath::Abs(Goal - Slot.Set) > .02f || (Goal != Slot.Set && FMath::Abs(Goal) >= 1.f)) { Slot.Set = Goal; Looks[At]->SetScalarParameterValue(TEXT("Opacity"), Goal); }
            if (!Decals[At]->IsVisible()) Decals[At]->SetVisibility(true);
            ++Up[P];
        }
    if (!bSaid && Show >= 1.f && Up[Kerbs] + Up[Marks] + Up[Grain] > 0)
    {
        bSaid = true;
        UE_LOG(LogTemp, Display, TEXT("PALM_ROADDETAIL up grain=%d marks=%d kerbs=%d verges=%d walks=%d"), Up[Grain], Up[Marks], Up[Kerbs], Up[Verges], bRelief ? Walks.Num() : 0);
    }
}

FString UPalmRoadDetail::Status() const
{
    int32 Up[Parts] = {}, Lawns = 0;
    for (int32 P = 0; P < Parts; ++P) for (const FSlot& Slot : Pools[P].Slots) Up[P] += Slot.Key != 0 ? 1 : 0;
    for (const FStone& Stone : Stones) Lawns += Stone.Lawn > 0 ? 1 : 0;
    return FString::Printf(TEXT("on=%d ready=%d grain=%d marks=%d kerbs=%d verges=%d stones=%d lawns=%d walks=%d hung=%d wet=%.2f"), bOn ? 1 : 0, bReady ? 1 : 0, Up[Grain], Up[Marks], Up[Kerbs], Up[Verges],
        Stones.Num(), Lawns, bRelief ? Walks.Num() : 0, Hung, WetShown);
}
