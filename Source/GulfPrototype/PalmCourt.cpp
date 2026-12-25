#include "PalmCourt.h"

#include "PalmCityState.h"
#include "PalmCourtPlan.h"
#include "PalmFrontage.h"
#include "PalmMap.h"
#include "PalmMapBeachWk.h"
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
#include "Materials/MaterialInstanceDynamic.h"
#include "MeshDescription.h"
#include "TextureResource.h"
#include "UObject/UObjectIterator.h"

namespace
{
TAutoConsoleVariable<int32> CVarCourt(TEXT("palm.Court"), 1, TEXT("1 = the bare asphalt between the houses that people cross is a court with stone slabs, beds, shrubs, palms and lamps on posts. 0 = bare asphalt."));

constexpr double CourtFrom = 26000., CourtSoon = 7000.;     // so far from it is it built, and here in a hurry
constexpr double CourtReach = 700.;                         // of the ground on both sides of a way that belongs to it
constexpr double CourtHigh = 1500., CourtHead = 255.;       // what is above the first is sky, what hangs above the second is a roof
constexpr int32 CourtLeast = 400;                           // so many square metres have to be bare, or it is no court

/** One of the three pictures. It goes on beyond its edges. */
UTexture2D* CourtSheet(const TArray<TArray<FColor>>& Copies, bool bColour)
{
    constexpr int32 Side = PalmCourtPlan::Side;
    UTexture2D* const Made = Copies.Num() && Copies[0].Num() == Side * Side ? UTexture2D::CreateTransient(Side, Side, PF_B8G8R8A8) : nullptr;
    if (!Made || !Made->GetPlatformData() || Made->GetPlatformData()->Mips.Num() < 1) return nullptr;
    Made->SRGB = bColour;
    Made->NeverStream = true;
    Made->Filter = TextureFilter::TF_Default;
    Made->AddressX = Made->AddressY = TextureAddress::TA_Wrap;
    for (int32 M = 0; M < Copies.Num(); ++M)
    {
        if (M > 0) Made->GetPlatformData()->Mips.Add(new FTexture2DMipMap(FMath::Max(1, Side >> M), FMath::Max(1, Side >> M), 1));
        FTexture2DMipMap& Mip = Made->GetPlatformData()->Mips[M];
        const int64 Bytes = int64(Copies[M].Num()) * sizeof(FColor);
        void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
        if (M > 0) Data = Mip.BulkData.Realloc(Bytes);
        FMemory::Memcpy(Data, Copies[M].GetData(), Bytes);
        Mip.BulkData.Unlock();
    }
    Made->UpdateResource();
    return Made;
}

bool Crosses(const PalmCourtPlan::FWay& Up, const PalmCourtPlan::FWay& Over)
{
    return Over.From.X <= Up.From.X + 1. && Over.To.X >= Up.From.X - 1. && Up.From.Y <= Over.From.Y + 1. && Up.To.Y >= Over.From.Y - 1.;
}
}

struct UPalmCourt::FStock
{
    PalmCourtPlan::FCourt Court;
    PalmCourtPlan::FLaid Laid;
    FPalmCast Floor, Rims, Cards;
    TArray<FPalmCast> Parts;
    TArray<TArray<FColor>> Pictures[3];
    int32 Bare = 0;
    double Planned = 0.;
    bool bPictures = false;
};

void UPalmCourt::Deinitialize()
{
    Holder = nullptr;       // it goes with the world
    Clear();
    Super::Deinitialize();
}

void UPalmCourt::Clear()
{
    if (IsValid(Holder)) Holder->Destroy();
    Holder = nullptr;
    if (UPalmFrontage* const Front = GetWorld() ? GetWorld()->GetSubsystem<UPalmFrontage>() : nullptr) Front->Join({});
    Kept.Reset();
    Slabs.Reset();
    Yards.Reset();          // the background keeps its own hold on what it makes
    Used.Reset();
    LastAsphalt = nullptr;
    NightShown = WetShown = -1.f;
    bFound = false;
}

void UPalmCourt::Find()
{
    TArray<PalmCourtPlan::FWay> Ups, Overs;
    for (int32 I = 0; I < PalmBeachWalk::StripCount(); ++I)
    {
        FVector From, To;
        float Half = 0.f;
        bool bSand = false;
        if (!PalmBeachWalk::Strip(I, From, To, Half, bSand) || bSand || FMath::Abs(From.Z) > 6. || FMath::Abs(To.Z) > 6. || FVector::DistSquared2D(From, To) < 1000. * 1000.) continue;
        const PalmCourtPlan::FWay Way{FVector2D(FMath::Min(From.X, To.X), FMath::Min(From.Y, To.Y)), FVector2D(FMath::Max(From.X, To.X), FMath::Max(From.Y, To.Y)), FMath::Max(double(Half), 60.)};
        if (FMath::Abs(From.X - To.X) < 1.) Ups.Add(Way);
        else if (FMath::Abs(From.Y - To.Y) < 1.) Overs.Add(Way);
    }
    // Ways that cross one another belong together. Along the streets few do, and far from each other.
    TArray<FBox2D> Nets;
    TArray<int32> OfUp, OfOver;
    OfUp.Init(INDEX_NONE, Ups.Num());
    OfOver.Init(INDEX_NONE, Overs.Num());
    for (int32 First = 0; First < Ups.Num(); ++First)
    {
        if (OfUp[First] != INDEX_NONE) continue;
        TArray<int32> Open = {First}, Mine, Across;
        OfUp[First] = First;
        while (Open.Num())
        {
            const int32 Up = Open.Pop(EAllowShrinking::No);
            Mine.Add(Up);
            for (int32 O = 0; O < Overs.Num(); ++O)
            {
                if (OfOver[O] != INDEX_NONE || !Crosses(Ups[Up], Overs[O])) continue;
                OfOver[O] = First;
                Across.Add(O);
                for (int32 U = 0; U < Ups.Num(); ++U) if (OfUp[U] == INDEX_NONE && Crosses(Ups[U], Overs[O])) { OfUp[U] = First; Open.Add(U); }
            }
        }
        int32 Close = 0;
        for (const int32 A : Mine) for (const int32 B : Mine) if (const double Off = Ups[B].From.X - Ups[A].From.X; Off > 200. && Off < 900.) { ++Close; break; }
        int32 CloseToo = 0;
        for (const int32 A : Across) for (const int32 B : Across) if (const double Off = Overs[B].From.Y - Overs[A].From.Y; Off > 200. && Off < 900.) { ++CloseToo; break; }
        if (Close < 4 || CloseToo < 4) continue;
        FBox2D& Is = Nets.Emplace_GetRef(ForceInit);
        for (const int32 A : Mine) { Is += Ups[A].From; Is += Ups[A].To; }
        for (const int32 A : Across) { Is += Overs[A].From; Is += Overs[A].To; }
    }
    // One net may lie within another and never cross it: that is one court and not two.
    for (int32 I = Nets.Num() - 1; I >= 0; --I)
        for (int32 K = 0; K < Nets.Num(); ++K) if (K != I && Nets[K].ExpandBy(10.).IsInside(Nets[I])) { Nets.RemoveAt(I); break; }
    for (const FBox2D& Net : Nets)
    {
        FYard& Yard = Yards.AddDefaulted_GetRef();
        Yard.Stock = MakeShared<FStock, ESPMode::ThreadSafe>();
        Yard.Is = Net;
        PalmCourtPlan::FCourt& Court = Yard.Stock->Court;
        // All ways that come by, whichever net they belong to: nothing may stand on any of them.
        const FBox2D Around = Net.ExpandBy(CourtReach);
        for (const TArray<PalmCourtPlan::FWay>* const Of : {&Ups, &Overs}) for (const PalmCourtPlan::FWay& Way : *Of) if (Around.Intersect(FBox2D(Way.From, Way.To))) Court.Ways.Add(Way);
        Court.Low = FIntPoint(FMath::FloorToInt32((Yard.Is.Min.X - CourtReach) / PalmCourtPlan::Step), FMath::FloorToInt32((Yard.Is.Min.Y - CourtReach) / PalmCourtPlan::Step));
        Court.Size = FIntPoint(FMath::CeilToInt32((Yard.Is.Max.X + CourtReach) / PalmCourtPlan::Step), FMath::CeilToInt32((Yard.Is.Max.Y + CourtReach) / PalmCourtPlan::Step)) - Court.Low + FIntPoint(1, 1);
        Court.Middle = FVector(Yard.Is.GetCenter(), 0.);
        Court.Ground.Init(uint8(PalmCourtPlan::Unasked), Court.Size.X * Court.Size.Y);
        // What two of them reach belongs to the first.
        for (int32 I = 0; I + 1 < Yards.Num(); ++I)
        {
            const PalmCourtPlan::FCourt& Other = Yards[I].Stock->Court;
            for (int32 Y = FMath::Max(Court.Low.Y, Other.Low.Y); Y < FMath::Min(Court.Low.Y + Court.Size.Y, Other.Low.Y + Other.Size.Y); ++Y)
                for (int32 X = FMath::Max(Court.Low.X, Other.Low.X); X < FMath::Min(Court.Low.X + Court.Size.X, Other.Low.X + Other.Size.X); ++X)
                    Court.Ground[(Y - Court.Low.Y) * Court.Size.X + X - Court.Low.X] = PalmCourtPlan::Below;
        }
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_COURT found=%d ways=%d+%d"), Yards.Num(), Ups.Num(), Overs.Num());
}

bool UPalmCourt::IsAsphalt(const FHitResult& Hit)
{
    const UStaticMeshComponent* const Part = Cast<UStaticMeshComponent>(Hit.GetComponent());
    if (!Part || !Part->GetStaticMesh()) return false;
    if (Part == LastAsphalt) return true;
    if (!Part->GetStaticMesh()->GetName().StartsWith(TEXT("SM_Street_Sidewalk"))) return false;
    FBox Box = Part->Bounds.GetBox();
    const UInstancedStaticMeshComponent* const Many = Cast<UInstancedStaticMeshComponent>(Part);
    if (Many)
    {
        FTransform At;
        if (!Many->GetInstanceTransform(Hit.Item, At, true)) return false;
        Box = Part->GetStaticMesh()->GetBoundingBox().TransformBy(At);
    }
    const FVector Half = Box.GetExtent();
    const UMaterialInterface* const Paint = Part->GetMaterial(0);
    if (Half.X < 700. || Half.Y < 700. || Half.Z > 4. || !Paint || !Paint->GetName().Contains(TEXT("Asphalt"))) return false;
    if (!Many) LastAsphalt = Part;
    return true;
}

bool UPalmCourt::Feel(FYard& Yard, int32 Most)
{
    UWorld& World = *GetWorld();
    PalmCourtPlan::FCourt& Court = Yard.Stock->Court;
    const FCollisionObjectQueryParams Things(ECC_WorldStatic);
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmCourt), true);
    LastAsphalt = nullptr;
    for (int32 Rays = 0, Looked = 0; Yard.Next < Court.Ground.Num() && Rays < Most && Looked < Most * 6; ++Yard.Next, ++Looked)
    {
        if (Court.Ground[Yard.Next] != PalmCourtPlan::Unasked) continue;
        const FVector2D At((Court.Low.X + Yard.Next % Court.Size.X) * PalmCourtPlan::Step, (Court.Low.Y + Yard.Next / Court.Size.X) * PalmCourtPlan::Step);
        const bool bNear = Court.Ways.ContainsByPredicate([&At](const PalmCourtPlan::FWay& Way)
        {
            const FVector2D Off(FMath::Max3(Way.From.X - At.X, 0., At.X - Way.To.X), FMath::Max3(Way.From.Y - At.Y, 0., At.Y - Way.To.Y));
            return Off.SizeSquared() < CourtReach * CourtReach;
        });
        if (!bNear) continue;
        FHitResult Hit;
        const FVector Low(At, -60.);
        bool bHit = World.LineTraceSingleByObjectType(Hit, FVector(At, CourtHigh), Low, Things, Query);
        ++Rays;
        const bool bRoof = bHit && Hit.ImpactPoint.Z > CourtHead;
        if (bRoof)
        {
            bHit = World.LineTraceSingleByObjectType(Hit, FVector(At, CourtHead), Low, Things, Query);
            ++Rays;
        }
        uint8& Is = Court.Ground[Yard.Next];
        if (!bHit || Hit.ImpactPoint.Z < -2.) Is = PalmCourtPlan::Below;
        else if (Hit.ImpactPoint.Z > .9 || Hit.bStartPenetrating) Is = PalmCourtPlan::Above;
        else if (!IsAsphalt(Hit)) Is = PalmCourtPlan::Below;           // it has a floor already
        else
        {
            Is = bRoof ? PalmCourtPlan::Roofed : PalmCourtPlan::Bare;
            ++Yard.Stock->Bare;
        }
        Yard.Rays += bRoof ? 2 : 1;
    }
    return Yard.Next >= Court.Ground.Num();
}

void UPalmCourt::Plan(FYard& Yard)
{
    Yard.Stock->bPictures = Kept.Num() < 3;         // another may have been at it when this one came near
    Yard.Work = UE::Tasks::Launch(UE_SOURCE_LOCATION, [Into = Yard.Stock]()
    {
        const double From = FPlatformTime::Seconds();
        PalmCourtPlan::Lay(Into->Court, Into->Laid);
        Into->Floor = FPalmCast::Of(Into->Laid.Floor);
        Into->Rims = FPalmCast::Of(Into->Laid.Rims);
        Into->Cards = FPalmCast::Of(Into->Laid.Cards);
        for (const PalmCourtPlan::FPart& Each : Into->Laid.Parts) Into->Parts.Add(FPalmCast::Of(Each.Model));
        if (Into->bPictures)
        {
            FPalmPicture Pictures[3];
            PalmCourtPlan::Pave(Pictures[0], Pictures[1], Pictures[2]);
            for (int32 K = 0; K < 3; ++K) Into->Pictures[K] = Pictures[K].Copies();
        }
        Into->Planned = FPlatformTime::Seconds() - From;
    }, UE::Tasks::ETaskPriority::BackgroundNormal);
}

UStaticMeshComponent* UPalmCourt::Put(FYard& Yard, UStaticMesh* Mesh, float Far, bool bShadow, bool bBody)
{
    if (!Mesh || !IsValid(Holder)) return nullptr;
    UStaticMeshComponent* const Part = NewObject<UStaticMeshComponent>(Holder, NAME_None, RF_Transient);
    Holder->AddInstanceComponent(Part);
    Part->SetMobility(EComponentMobility::Movable);
    Part->SetStaticMesh(Mesh);
    if (bBody) Part->SetCollisionProfileName(TEXT("BlockAll")); else Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Part->SetGenerateOverlapEvents(false);
    Part->SetCanEverAffectNavigation(false);
    Part->SetCastShadow(bShadow);
    Part->SetReceivesDecals(true);
    Part->SetVisibleInRayTracing(false);
    Part->bAffectDistanceFieldLighting = false;
    Part->bAffectDynamicIndirectLighting = false;
    Part->SetupAttachment(Holder->GetRootComponent());
    Part->SetRelativeLocation(Yard.Stock->Court.Middle);
    if (Far > 0.f) Part->SetCullDistance(Far);
    Part->RegisterComponent();
    return Part;
}

void UPalmCourt::Plant(FYard& Yard)
{
    // The two shrubs and the two palms of the map that it has most of; of the palms only such as fit into a bed.
    TMap<UStaticMesh*, int32> Many[2];
    for (TObjectIterator<UInstancedStaticMeshComponent> It; It; ++It)
    {
        const UInstancedStaticMeshComponent* const Part = *It;
        UStaticMesh* const Mesh = IsValid(Part) && Part->GetWorld() == GetWorld() && Part->IsRegistered() && Part->GetOwner() != Holder ? Part->GetStaticMesh().Get() : nullptr;
        if (!Mesh) continue;
        const FBox Box = Mesh->GetBoundingBox();
        const FVector Size = Box.GetSize();
        if (Mesh->GetName().Contains(TEXT("Shrub")) && Size.X > 90. && Size.X < 260. && Size.Z > 45. && Size.Z < 170.) Many[0].FindOrAdd(Mesh) += Part->GetInstanceCount();
        else if (Mesh->GetName().Contains(TEXT("Palm")) && Size.X > 350. && Size.Y > 350. && Box.Max.Z > 480. && Box.Max.Z < 950.) Many[1].FindOrAdd(Mesh) += Part->GetInstanceCount();
    }
    for (int32 Kind = 0; Kind < 2; ++Kind)
    {
        Many[Kind].ValueSort([](int32 A, int32 B) { return A > B; });
        TArray<UStaticMesh*> Best;
        for (const TPair<UStaticMesh*, int32>& Each : Many[Kind]) if (Best.Num() < 2) Best.Add(Each.Key);
        TArray<FTransform> At[2];
        int32 Nth = 0;
        for (const PalmFrontShapes::FGreen& Green : Yard.Stock->Laid.Greens)
            if (Best.Num() && Green.bPalm == (Kind == 1)) At[Nth++ % Best.Num()].Emplace(FRotator(0., Green.Yaw, 0.), Green.At, FVector(Green.Size));
        for (int32 K = 0; K < Best.Num(); ++K)
        {
            UInstancedStaticMeshComponent* const Part = At[K].Num() ? PalmTinyMany(Holder, Best[K], true, false) : nullptr;
            if (!Part) continue;
            Part->SetCullDistances(0, Kind ? 60000 : 16000);
            Part->SetWorldPositionOffsetDisableDistance(Kind ? 8000 : 2000);       // as far as the wind moves those of the map
            Part->AddInstances(At[K], false, true);
            Part->RegisterComponent();
        }
    }
}

bool UPalmCourt::Build(FYard& Yard)
{
    FStock& Stock = *Yard.Stock;
    const UPalmFrontage* const Front = GetWorld()->GetSubsystem<UPalmFrontage>();
    const TArray<UMaterialInterface*> By = {Front->Skin(FPalmModel::Solid), Front->Skin(FPalmModel::Cut), Front->Skin(FPalmModel::Lamp)};
    PalmCity::Did(TEXT("court"));
    const int32 Step = Yard.Next++;
    if (Step < 3)
    {
        if (!Stock.bPictures || Kept.Num() > Step) return false;
        Kept.Add(CourtSheet(Stock.Pictures[Step], Step == 0));
        Stock.Pictures[Step].Empty();
        return false;
    }
    if (Step == 3)
    {
        UMaterialInterface* const Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/World/Materials/M_Palm_Solid.M_Palm_Solid"), nullptr, LOAD_NoWarn | LOAD_Quiet);
        while (Slabs.Num() < 2)
        {
            UMaterialInstanceDynamic* const Made = Base ? UMaterialInstanceDynamic::Create(Base, this) : nullptr;
            Slabs.Add(Made);
            if (!Made || Kept.Num() < 3) continue;
            Made->SetTextureParameterValue(TEXT("Albedo"), Cast<UTexture>(Kept[0]));
            Made->SetTextureParameterValue(TEXT("Normals"), Cast<UTexture>(Kept[1]));
            Made->SetTextureParameterValue(TEXT("SurfaceMask"), Cast<UTexture>(Kept[2]));
            Made->SetVectorParameterValue(TEXT("Glow"), FLinearColor::Black);
            Made->SetVectorParameterValue(TEXT("UVScale"), FLinearColor(1.f, 1.f, 0.f, 0.f));
            Made->SetVectorParameterValue(TEXT("UVOffset"), FLinearColor(0.f, 0.f, 0.f, 0.f));
            Made->SetScalarParameterValue(TEXT("Metallic"), 0.f);
            Made->SetScalarParameterValue(TEXT("Opacity"), 1.f);
            Made->SetScalarParameterValue(TEXT("UseSurfaceMask"), 1.f);
        }
        WetShown = -1.f;
        return false;
    }
    if (Step == 4) { Put(Yard, Stock.Floor.Mesh(this, {Slabs[0].Get(), Slabs[1].Get()}), 0.f, false, false); return false; }
    if (Step == 5) { Put(Yard, Stock.Rims.Mesh(this, By), 14000.f, false, false); return false; }
    if (Step == 6)
    {
        if (UMaterialInterface* const Glow = Front->Skin(FPalmModel::Slots))
            if (UStaticMeshComponent* const Card = Put(Yard, Stock.Cards.Mesh(this, {Glow}), 12000.f, false, false)) { Card->SetVisibility(false); Yard.Cards.Add(Card); }
        NightShown = -1.f;
        return false;
    }
    if (Step == 7) { Plant(Yard); return false; }
    if (Stock.Parts.IsValidIndex(Step - 8)) { Put(Yard, Stock.Parts[Step - 8].Mesh(this, By, Stock.Laid.Parts[Step - 8].Bodies), 40000.f, true, true); return false; }

    TArray<PalmFrontShapes::FLamp> Lit;
    for (const FVector& Each : Stock.Laid.Lamps) Lit.Add({Each, 0, true, 0.f});
    if (Lit.Num()) GetWorld()->GetSubsystem<UPalmFrontage>()->Join(Lit);

    int32 Tris = Stock.Floor.Tris + Stock.Rims.Tris, Palms = 0;
    for (const FPalmCast& Each : Stock.Parts) Tris += Each.Tris;
    for (const PalmFrontShapes::FGreen& Each : Stock.Laid.Greens) Palms += Each.bPalm ? 1 : 0;
    UE_LOG(LogTemp, Display, TEXT("PALM_COURT done bare=%d squares=%d beds=%d parts=%d shrubs=%d palms=%d lamps=%d tris=%d rays=%d frames=%d plan_ms=%.0f build_ms=%.1f paint=%d"), Stock.Bare, Stock.Laid.Squares, Stock.Laid.Beds, Stock.Parts.Num(),
        Stock.Laid.Greens.Num() - Palms, Palms, Stock.Laid.Lamps.Num(), Tris, Yard.Rays, Yard.Frames, Stock.Planned * 1000., Yard.Seconds * 1000., Slabs[0] ? 1 : 0);
    Yard.Stock.Reset();
    return true;
}

void UPalmCourt::Shine(float Night)
{
    NightShown = Night;
    for (const FYard& Yard : Yards)
        for (const TWeakObjectPtr<UStaticMeshComponent>& Each : Yard.Cards) if (UStaticMeshComponent* const Card = Each.Get()) Card->SetVisibility(Night > .02f);
}

void UPalmCourt::Soak(float Wet)
{
    WetShown = Wet;
    const FLinearColor Light(.86f, .84f, .80f), Dark(.40f, .29f, .25f);
    for (int32 K = 0; K < Slabs.Num(); ++K)
    {
        if (!Slabs[K]) continue;
        Slabs[K]->SetVectorParameterValue(TEXT("Tint"), (K ? Dark : Light) * (1.f - .42f * Wet));
        Slabs[K]->SetVectorParameterValue(TEXT("MaskMinimum"), FLinearColor(0.f, 0.f, .74f * Wet, 0.f));
    }
}

void UPalmCourt::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UWorld* const World = GetWorld();
    if (!World || !PalmMap::Of(World).bLanes) return;
    const UPalmFrontage* const Front = World->GetSubsystem<UPalmFrontage>();
    UMaterialInterface* const Paint = Front ? Front->Skin(FPalmModel::Solid) : nullptr;
    const bool bOn = CVarCourt.GetValueOnGameThread() != 0;
    // The fronts may be put up anew, with other paint, or be taken away for good, and it wears what they wear.
    if (bFound && (!bOn || (Paint ? Used.Get() != Paint : !Front || Front->IsSettled()) || (Yards.Num() && !IsValid(Holder)))) Clear();
    if (!bOn || !Paint || !Black.Look(World) || !Black.bGround) return;
    if (!bFound)
    {
        if (PalmBeachWalk::StripCount() == 0) return;
        Find();
        bFound = true;
        Used = Paint;
        Holder = Yards.Num() ? PalmTinyHolder(*World) : nullptr;
        if (!Holder) Yards.Reset();
        return;
    }
    const APlayerController* const PC = World->GetFirstPlayerController();
    if (Yards.IsEmpty() || !PC || !PC->PlayerCameraManager) return;
    const FVector2D Eye(PC->PlayerCameraManager->GetCameraLocation());
    for (FYard& Yard : Yards)
    {
        if (Yard.Stage == EStage::Stands || Yard.Stage == EStage::Nothing) continue;
        const double Away = FMath::Sqrt(Yard.Is.ComputeSquaredDistanceToPoint(Eye));
        if (Yard.Stage == EStage::Far && Away > CourtFrom) continue;
        const double From = FPlatformTime::Seconds();
        const bool bSoon = Away < CourtSoon;
        ++Yard.Frames;
        switch (Yard.Stage)
        {
        case EStage::Far:
            Yard.Stage = EStage::Feels;
            [[fallthrough]];
        case EStage::Feels:
            if (!Feel(Yard, Black.bNow ? 2500 : bSoon ? 500 : 70)) break;
            Yard.Next = 0;
            Yard.Stage = Yard.Stock->Bare < CourtLeast ? EStage::Nothing : EStage::Plans;
            if (Yard.Stage == EStage::Plans) { Plan(Yard); break; }
            UE_LOG(LogTemp, Display, TEXT("PALM_COURT nothing bare=%d rays=%d, it stays as it is"), Yard.Stock->Bare, Yard.Rays);
            break;
        case EStage::Plans:
            if (Yard.Work.IsCompleted()) Yard.Stage = EStage::Builds;
            break;
        case EStage::Builds:
            if (Black.Build([this, &Yard]() { return Build(Yard); })) Yard.Stage = EStage::Stands;
            break;
        default: break;
        }
        Yard.Seconds += FPlatformTime::Seconds() - From;
        break;          // one after the other
    }
    const float Night = UPalmMapStage::DayRaised(World) ? 0.f : FMath::GetMappedRangeValueClamped(FVector2f(.15f, .6f), FVector2f(0.f, 1.f), PalmCity::Dark(World)), Wet = FMath::Clamp(PalmCity::Now(World).Wet, 0.f, 1.f);
    if (NightShown < 0.f || (Night > .02f) != (NightShown > .02f)) Shine(Night);
    if (Slabs.Num() && (WetShown < 0.f || FMath::Abs(Wet - WetShown) > .03f)) Soak(Wet);
}
