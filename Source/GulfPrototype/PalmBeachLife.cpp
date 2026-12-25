#include "PalmBeachLife.h"

#include "PalmBeachArt.h"
#include "PalmCityState.h"
#include "PalmMap.h"
#include "PalmMapBeachWk.h"
#include "PalmPaper.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DecalComponent.h"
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

namespace
{
TAutoConsoleVariable<int32> CVarBeachLife(TEXT("palm.BeachLife"), 1, TEXT("1 = wet and dry sand, tracks, shades, towers and boats on the beach. 0 = the bare sand of the map."));
TAutoConsoleVariable<float> CVarBeachSand(TEXT("palm.BeachLife.Sand"), 1.f, TEXT("How strong the colours are that lie on the sand of the beach, 0 to 1. For the next time it is put up."));

enum EFlat : int32 { ShoreA, ShoreB, PaleSand, DarkSand, Feet, Laid };
const TCHAR* const PaintPaths[] = {TEXT("/Game/PalmHeat/World/Materials/M_Palm_Solid.M_Palm_Solid"), TEXT("/Game/PalmHeat/World/Materials/M_Palm_Masked.M_Palm_Masked"),
    TEXT("/Game/PalmHeat/Ground/Materials/M_PG_DecalC.M_PG_DecalC"), TEXT("/Game/PalmHeat/Ground/Materials/M_PG_DecalCR.M_PG_DecalCR")};
constexpr double Sinks = 4.;           // a foot in the sand

void Shoreline(double& Edge, double& Level)
{
#define PALM_DRESS_SHORE(X, Z) Edge = X; Level = Z;
#include "PalmMapBeach_Dress.inl"
}

bool IsFlat(EPalmBeach Kind) { return Kind == EPalmBeach::Scuffs || Kind == EPalmBeach::Pale || Kind == EPalmBeach::Dark; }
// The shades and cabanas change with the hour, the rest does not.
bool IsCloth(EPalmBeach Kind) { return Kind == EPalmBeach::Shade || Kind == EPalmBeach::Cabana; }
bool IsDay(float Hour) { return Hour > 7.2f && Hour < 19.7f; }
}

struct UPalmBeachLife::FStock
{
    FPalmLetters Letters;
    TArray<TArray<FColor>> Pictures[5];         // the shore, how wet it is, pale, dark, feet
    TArray<TArray<FColor>> Things;
    TArray<FPalmCast> Casts;                    // by part: one, or a large and a small
    TArray<TArray<FBox>> Solids;
    double Took = 0.;
};

void UPalmBeachLife::Deinitialize()
{
    Holder = nullptr;       // it goes with the world, and so do they
    Clear();
    Super::Deinitialize();
}

void UPalmBeachLife::Clear()
{
    if (IsValid(Holder)) Holder->Destroy();
    Holder = nullptr;
    Kept.Reset();
    Skins.Reset();
    Flat.Reset();
    Meshes.Reset();
    Stock.Reset();          // the background keeps its own hold on it
    Work = UE::Tasks::FTask();
    Things.Reset();
    Parts.Reset();
    Order.Reset();
    Flats.Reset();
    Scuffs.Reset();
    Stage = EStage::Waits;
    Next = Tris = Dropped = 0;
    Seconds = Took = Waited = 0.;
    LookAt = Asked = 0.f;
    Hour = -1.f;
    bMade[0] = bMade[1] = bWorks = bWorksDay = bFew = bSaid = false;
}

bool UPalmBeachLife::Start()
{
    // People stand on the sand: they say how far the beach goes, and where nothing may stand.
    TArray<FVector> Keep;
    double Low = MAX_dbl, High = -MAX_dbl;
    Shoreline(Edge, Level);
    if (Edge == 0.) { bFailed = true; return false; }
    Sea = FMath::Sign(Edge);
    for (int32 I = 0; I < PalmBeachWalk::StripCount(); ++I)
    {
        FVector A, B;
        float Half = 0.f;
        bool bSand = false;
        if (!PalmBeachWalk::Strip(I, A, B, Half, bSand) || !bSand) continue;
        for (int32 K = 0; K < 3; ++K)
        {
            const FVector P = FMath::Lerp(A, B, K * .5);
            Keep.Emplace(Sea * (Edge - P.X), Sea * P.Y, Half + 50.);
            Low = FMath::Min(Low, Sea * P.Y);
            High = FMath::Max(High, Sea * P.Y);
        }
    }
    if (Keep.Num() == 0) return false;
    TArray<UMaterialInterface*> Base;
    for (const TCHAR* const Path : PaintPaths) Base.Add(LoadObject<UMaterialInterface>(nullptr, Path));
    if (!Base[0] || !Base[1])
    {
        UE_LOG(LogTemp, Display, TEXT("PALM_BEACHLIFE no paint solid=%d cut=%d, the sand stays bare"), Base[0] ? 1 : 0, Base[1] ? 1 : 0);
        bFailed = true;
        return false;
    }
    Holder = PalmTinyHolder(*GetWorld());
    if (!Holder) return false;
    From = Low - 1500.;
    To = High + 1500.;
    for (int32 I = 0; I < 2; ++I)
        if (UMaterialInstanceDynamic* const Skin = UMaterialInstanceDynamic::Create(Base[I], this))
        {
            // The picture is a quarter as wide as the one its places are counted in.
            Skin->SetVectorParameterValue(TEXT("Tint"), FLinearColor::White);
            Skin->SetVectorParameterValue(TEXT("Glow"), FLinearColor::Black);
            Skin->SetVectorParameterValue(TEXT("UVScale"), FLinearColor(PalmBeachArt::Times, PalmBeachArt::Times, 0.f, 0.f));
            Skin->SetVectorParameterValue(TEXT("UVOffset"), FLinearColor(0.f, 0.f, 0.f, 0.f));
            Skin->SetScalarParameterValue(TEXT("Roughness"), .74f);
            Skin->SetScalarParameterValue(TEXT("Metallic"), 0.f);
            Skin->SetScalarParameterValue(TEXT("Opacity"), 1.f);
            Skin->SetScalarParameterValue(TEXT("UseSurfaceMask"), 0.f);
            Skins.Add(Skin);
        }
    if (Skins.Num() < 2) { bFailed = true; return false; }
    const float Strength = FMath::Clamp(CVarBeachSand.GetValueOnGameThread(), 0.f, 1.f);
    for (int32 I = 0; I < Laid && Strength > 0.f; ++I)
    {
        // Wet sand shines, dry does not.
        UMaterialInterface* const Of = I <= ShoreB && Base[3] ? Base[3] : Base[2];
        UMaterialInstanceDynamic* const Paint = Of ? UMaterialInstanceDynamic::Create(Of, this) : nullptr;
        if (!Paint) { Flat.Reset(); break; }
        Paint->SetVectorParameterValue(TEXT("Tint"), FLinearColor::White);
        Paint->SetVectorParameterValue(TEXT("ColourLift"), FLinearColor(0.f, 0.f, 0.f, 0.f));
        Paint->SetVectorParameterValue(TEXT("UVScale"), FLinearColor(1.f, I <= ShoreB ? .5f : 1.f, 0.f, 0.f));
        Paint->SetVectorParameterValue(TEXT("UVOffset"), FLinearColor(0.f, I == ShoreB ? .5f : 0.f, 0.f, 0.f));
        Paint->SetScalarParameterValue(TEXT("Strength"), Strength);
        Paint->SetScalarParameterValue(TEXT("AlphaGain"), 1.f);
        Paint->SetScalarParameterValue(TEXT("AlphaBias"), 0.f);
        if (I <= ShoreB && Base[3])
        {
            Paint->SetScalarParameterValue(TEXT("UseSurfaceMask"), 1.f);
            Paint->SetVectorParameterValue(TEXT("MaskMinimum"), FLinearColor(0.f, 1.f, .12f, 0.f));
            Paint->SetVectorParameterValue(TEXT("MaskMaximum"), FLinearColor(0.f, 1.f, .80f, 1.f));
        }
        Flat.Add(Paint);
    }

    Things = PalmBeachShapes::Plan(From, To, Keep);
    Parts.SetNum(FMath::Max(1, FMath::CeilToInt32((To - From) / PalmBeachShapes::Long)));
    const APlayerController* const PC = GetWorld()->GetFirstPlayerController();
    const FVector Near = PC && PC->GetPawn() ? PC->GetPawn()->GetActorLocation() : PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
    for (int32 I = 0; I < Parts.Num(); ++I)
    {
        Parts[I].At = World(0., From + (I + .5) * PalmBeachShapes::Long, 0.);
        Order.Add(I);
    }
    Order.Sort([this, &Near](int32 A, int32 B) { return FVector::DistSquared2D(Parts[A].At, Near) < FVector::DistSquared2D(Parts[B].At, Near); });
    for (int32 I = 0; I < Things.Num(); ++I) if (IsFlat(Things[I].Kind)) Flats.Add(I);

    Stock = MakeShared<FStock, ESPMode::ThreadSafe>();
    FPalmLetters& Letters = Stock->Letters;
    Letters.Wide = 512;
    Letters.High = 64;
    for (const TCHAR* const Each : PalmBeachArt::Words()) Letters.Words.Add(Each);
    // Without letters the signs are bare boards.
    PalmCity::Did(TEXT("beach words"));
    if (!FPalmPaper::Letters(*GetWorld(), PalmBeachArt::Words(), FIntPoint(Letters.Wide, Letters.High), Letters.Ink)) Letters.Ink.Init(0, Letters.Wide * Letters.High * Letters.Words.Num());
    Work = UE::Tasks::Launch(UE_SOURCE_LOCATION, [Into = Stock, bSand = Flat.Num() > 0]()
    {
        const double Begun = FPlatformTime::Seconds();
        Into->Letters.Measure();
        FPalmPicture Whole;
        PalmBeachArt::Things(Whole, Into->Letters);
        Into->Things = Whole.Copies();
        if (bSand)
        {
            FPalmPicture Gloss;
            PalmBeachArt::Shore(Whole, Gloss);
            Into->Pictures[0] = Whole.Copies();
            Into->Pictures[1] = Gloss.Copies();
            for (int32 K = 0; K < 2; ++K) { PalmBeachArt::Patch(Whole, K == 0); Into->Pictures[2 + K] = Whole.Copies(); }
            PalmBeachArt::Scuffs(Whole);
            Into->Pictures[4] = Whole.Copies();
        }
        Into->Took = FPlatformTime::Seconds() - Begun;
    });
    return true;
}

bool UPalmBeachLife::Dye()
{
    using namespace PalmBeachArt;
    const FIntPoint Sizes[] = {FIntPoint(ThingSide, ThingSide), FIntPoint(ShoreWide, ShoreHigh), FIntPoint(GlossWide, GlossHigh), FIntPoint(PatchSide, PatchSide), FIntPoint(PatchSide, PatchSide), FIntPoint(PatchSide, PatchSide)};
    if (Next >= (Flat.Num() ? 6 : 1)) return true;
    TArray<TArray<FColor>>& Mips = Next ? Stock->Pictures[Next - 1] : Stock->Things;
    UTexture2D* const Picture = Mips.Num() ? FPalmPaper::Texture(Sizes[Next], Mips, true) : nullptr;
    Mips.Empty();
    PalmCity::Did(TEXT("beach picture"));
    if (!Picture)
    {
        // The things without a colour are nothing to look at; the sand can do without.
        if (Next == 0) { bFailed = true; return true; }
        Flat.Reset();
        return true;
    }
    Kept.Add(Picture);
    const auto Wear = [&](int32 I, const TCHAR* Name) { if (Flat.IsValidIndex(I) && Flat[I]) Flat[I]->SetTextureParameterValue(Name, Picture); };
    if (Next == 0) for (UMaterialInterface* const Skin : Skins) { if (UMaterialInstanceDynamic* const Paint = Cast<UMaterialInstanceDynamic>(Skin)) { Paint->SetTextureParameterValue(TEXT("Albedo"), Picture); Paint->SetTextureParameterValue(TEXT("EmissiveMap"), Picture); } }
    else if (Next <= 2) for (const int32 I : {int32(ShoreA), int32(ShoreB)}) Wear(I, Next == 1 ? TEXT("Albedo") : TEXT("SurfaceMask"));
    else Wear(Next - 1, TEXT("Albedo"));
    ++Next;
    return false;
}

void UPalmBeachLife::Ask(FPalmBeachThing& Thing)
{
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmBeachLife), false);
    const auto High = [&](double In, double Along, double& Out)
    {
        const FVector At = World(In, Along, 0.);
        FHitResult Hit;
        if (!GetWorld()->LineTraceSingleByObjectType(Hit, At + FVector(0., 0., 1200.), At - FVector(0., 0., 400.), FCollisionObjectQueryParams(ECC_WorldStatic), Query)) return false;
        const UPrimitiveComponent* const Part = Hit.GetComponent();
        Out = Hit.ImpactPoint.Z - Level;
        return Part && Part->GetClass()->GetName().Contains(TEXT("Landscape")) && Hit.ImpactNormal.Z > .93;
    };
    double Up = 0.;
    bool bGood = High(Thing.In, Thing.Along, Up);
    if (IsFlat(Thing.Kind))
    {
        // It is laid on whatever is in its box, so that has to be shallow: a hill in it makes it smaller.
        Thing.Half = Thing.Kind == EPalmBeach::Scuffs ? 450. : Thing.Seed >= PalmBeachShapes::SmallPatch ? 1200. + 90. * (Thing.Seed * 37 % 10) : 2600. + 160. * (Thing.Seed * 37 % 10);
        double Least = Up, Most = Up;
        for (int32 Try = 0; bGood && Try < 4; ++Try)
        {
            Least = Most = Up;
            for (int32 K = 0; K < 8; ++K)
            {
                double Is = Up;
                const double A = UE_DOUBLE_PI * K / 4.;
                if (High(Thing.In + FMath::Cos(A) * Thing.Half, Thing.Along + FMath::Sin(A) * Thing.Half, Is)) { Least = FMath::Min(Least, Is); Most = FMath::Max(Most, Is); }
            }
            if (Most - Least < 50.) break;
            Thing.Half *= .66;
        }
        // The box is as deep as that, and its lid lies just over the highest of it. Turn is all the rest needs.
        Up = Most;
        bGood = bGood && Thing.Half > 200.;
    }
    else bGood = bGood && Up > 1.;
    Thing.Up = Up - (IsFlat(Thing.Kind) ? 0. : Sinks);
    if (!bGood) { Thing.Kind = EPalmBeach::Kinds; ++Dropped; }
}

void UPalmBeachLife::Send(bool bFirm, bool bDay)
{
    if (!Stock) Stock = MakeShared<FStock, ESPMode::ThreadSafe>();
    Stock->Casts.Reset();
    Stock->Solids.Reset();
    bWorks = true;
    bWorksDay = bDay;
    Work = UE::Tasks::Launch(UE_SOURCE_LOCATION, [Into = Stock, All = Things, Many = Parts.Num(), Begin = From, bFirm, bDay]()
    {
        const double Begun = FPlatformTime::Seconds();
        for (int32 P = 0; P < Many; ++P)
        {
            FPalmModel Large, Small;
            TArray<FBox> Solids;
            for (const FPalmBeachThing& Each : All)
            {
                if (Each.Kind == EPalmBeach::Kinds || IsFlat(Each.Kind) || IsCloth(Each.Kind) == bFirm) continue;
                if (FMath::Clamp(FMath::FloorToInt32((Each.Along - Begin) / PalmBeachShapes::Long), 0, Many - 1) != P) continue;
                // To the right, for whoever comes out of the water, is back along the shore; and the land lies behind.
                const double Right = -(Each.Along - Begin - (P + .5) * PalmBeachShapes::Long);
                FPalmModel& Tiny = bFirm ? Large : Small;
                Large.Origin = Tiny.Origin = FVector(Right, Each.Up, -Each.In);
                Large.Yaw = Tiny.Yaw = Each.Turn;
                PalmBeachShapes::Put(Each, bDay, Large, Tiny);
                if (!bFirm) continue;
                const double A = FMath::DegreesToRadians(Each.Turn), C = FMath::Cos(A), S = FMath::Sin(A);
                for (const FBox& Box : PalmBeachShapes::Solids(Each))
                {
                    // Turned with it, and then upright again: the turns are small, or a quarter.
                    const FVector M = Box.GetCenter(), H = Box.GetSize() * .5;
                    const double R = Right + M.X * C + M.Z * S, O = -Each.In + M.Z * C - M.X * S, Hr = FMath::Abs(H.X * C) + FMath::Abs(H.Z * S), Ho = FMath::Abs(H.Z * C) + FMath::Abs(H.X * S);
                    Solids.Emplace(FVector(O - Ho, -R - Hr, Each.Up + M.Y - H.Y), FVector(O + Ho, -R + Hr, Each.Up + M.Y + H.Y));
                }
            }
            Into->Casts.Add(FPalmCast::Of(Large));
            if (!bFirm) Into->Casts.Add(FPalmCast::Of(Small));
            Into->Solids.Add(MoveTemp(Solids));
        }
        Into->Took = FPlatformTime::Seconds() - Begun;
    });
}

void UPalmBeachLife::Build(int32 Part, int32 Layer)
{
    const bool bFirm = Layer == Firm, bSmall = Layer == DaySmall || Layer == NightSmall;
    const int32 I = bFirm ? Part : Part * 2 + (bSmall ? 1 : 0);
    if (!Stock || !Stock->Casts.IsValidIndex(I) || !IsValid(Holder)) return;
    UStaticMesh* const Mesh = Stock->Casts[I].Mesh(this, {Skins[0].Get(), Skins[1].Get(), Skins[0].Get()}, bFirm ? TConstArrayView<FBox>(Stock->Solids[Part]) : TConstArrayView<FBox>());
    PalmCity::Did(TEXT("beach"));
    if (!Mesh) return;
    Meshes.Add(Mesh);
    Tris += Stock->Casts[I].Tris;
    UStaticMeshComponent* const Look = NewObject<UStaticMeshComponent>(Holder, NAME_None, RF_Transient);
    Holder->AddInstanceComponent(Look);
    Look->SetMobility(EComponentMobility::Movable);
    Look->SetStaticMesh(Mesh);
    // Only what stands firm stops anybody. One steps over the towels, and a car goes through a shade.
    if (bFirm && Stock->Solids[Part].Num()) Look->SetCollisionProfileName(TEXT("BlockAll")); else Look->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Look->SetGenerateOverlapEvents(false);
    Look->SetCanEverAffectNavigation(false);
    Look->SetCastShadow(true);
    Look->SetReceivesDecals(false);
    Look->SetVisibleInRayTracing(false);
    Look->bAffectDistanceFieldLighting = false;
    Look->bAffectDynamicIndirectLighting = false;
    Look->SetupAttachment(Holder->GetRootComponent());
    Look->SetRelativeLocationAndRotation(Parts[Part].At, FRotator(0., Sea > 0. ? 0. : 180., 0.));
    Look->SetCullDistance(bFirm ? 110000.f : bSmall ? 22000.f : 80000.f);
    const bool bShows = bFirm || (Layer == Day || Layer == DaySmall) == Parts[Part].bDay;
    Look->SetVisibility(bShows);
    Look->RegisterComponent();
    Parts[Part].Look[Layer] = Look;
}

void UPalmBeachLife::Lay(int32 Which)
{
    // First the strips of the shore, then the patches and the feet.
    const bool bShore = Which < Parts.Num();
    if (!bShore && !Flats.IsValidIndex(Which - Parts.Num())) return;
    const FPalmBeachThing* const Thing = bShore ? nullptr : &Things[Flats[Which - Parts.Num()]];
    if (Thing && !IsFlat(Thing->Kind)) return;
    const int32 Paint = bShore ? (Which % 2 ? ShoreB : ShoreA) : Thing->Kind == EPalmBeach::Pale ? PaleSand : Thing->Kind == EPalmBeach::Dark ? DarkSand : Feet;
    if (!Flat.IsValidIndex(Paint) || !Flat[Paint] || !IsValid(Holder)) return;
    // It looks down; its picture runs to the right along Z, which is out to sea, and down along Y, which is along the shore.
    const FVector Out(Sea, 0., 0.);
    FQuat Way = FRotationMatrix::MakeFromXZ(FVector(0., 0., -1.), Out).ToQuat();
    FVector At, Size;
    if (bShore)
    {
        // The sand falls half a metre from its dry end to the water, and bodies stand on it: the lid of the box is no higher than it must be.
        FPalmBeachThing Dry;
        double Most = 30.;
        Dry.In = PalmBeachArt::ShoreDeep - PalmBeachArt::ShoreOver;
        Dry.Along = From + (Which + .5) * PalmBeachShapes::Long;
        const int32 Were = Dropped;
        Ask(Dry);
        if (Dry.Kind != EPalmBeach::Kinds) Most = FMath::Clamp(Dry.Up + Sinks, 10., 80.);
        Dropped = Were;
        const double Lid = Most + 10., Deep = Most + 70.;
        At = World(PalmBeachArt::ShoreDeep * .5 - PalmBeachArt::ShoreOver, Dry.Along, Lid - Deep * .5);
        Size = FVector(Deep * .5, PalmBeachShapes::Long * .5, PalmBeachArt::ShoreDeep * .5);
    }
    else
    {
        Way = FQuat(FVector::UpVector, FMath::DegreesToRadians(Thing->Turn)) * Way;
        At = World(Thing->In, Thing->Along, Thing->Up + 7. - 45.);
        Size = FVector(45., Thing->Half, Thing->Half);
    }
    UDecalComponent* const Decal = NewObject<UDecalComponent>(Holder, NAME_None, RF_Transient);
    Holder->AddInstanceComponent(Decal);
    Decal->SetMobility(EComponentMobility::Movable);
    Decal->SetupAttachment(Holder->GetRootComponent());
    Decal->SetRelativeLocationAndRotation(At, Way);
    Decal->DecalSize = Size;
    Decal->SortOrder = Paint == Feet ? 2 : bShore ? 1 : 0;
    // Feet are seen from near only.
    Decal->SetFadeScreenSize(Paint == Feet ? .09f : .008f);
    Decal->SetDecalMaterial(Flat[Paint]);
    Decal->RegisterComponent();
    if (Paint == Feet) Scuffs.Add(Decal);
}

bool UPalmBeachLife::Raise()
{
    switch (Stage)
    {
    case EStage::Waits:
        if (!Start()) return true;
        Stage = EStage::Paints;
        return true;
    case EStage::Paints:
        if (!Work.IsCompleted()) return true;
        if (Next == 0) Took = Stock->Took;
        if (!Dye()) break;
        if (bFailed) return true;
        Next = 0;
        Stage = EStage::Asks;
        break;
    case EStage::Asks:
        if (!Black.bGround) return true;
        for (int32 Many = 0; Many < 12 && Next < Things.Num(); ++Many) Ask(Things[Next++]);
        if (Next < Things.Num()) break;
        Next = 0;
        for (FPart& Part : Parts) Part.bDay = IsDay(PalmCity::Now(GetWorld()).Hour);
        Send(true, true);
        Stage = EStage::Casts;
        return true;
    case EStage::Casts:
        // The firm things first, and then the cloth as the hour wants it; the other cloth waits until it is asked for.
        if (!Work.IsCompleted()) return true;
        if (Next < Order.Num()) { Build(Order[Next++], Firm); break; }
        Took += Stock->Took;
        Next = 0;
        Send(false, Parts[0].bDay);
        Stage = EStage::Builds;
        return true;
    case EStage::Builds:
    {
        if (!Work.IsCompleted()) return true;
        if (Next < Order.Num() * 2) { Build(Order[Next / 2], (bWorksDay ? Day : Night) + Next % 2); ++Next; break; }
        Took += Stock->Took;
        bMade[bWorksDay ? 1 : 0] = true;
        bWorks = false;
        UE::Tasks::Launch(UE_SOURCE_LOCATION, [Old = MoveTemp(Stock)]() {});
        Stock.Reset();
        Next = 0;
        Stage = EStage::Lays;
        break;
    }
    case EStage::Lays:
    {
        for (int32 Many = 0; Many < 4 && Next < Parts.Num() + Flats.Num(); ++Many) Lay(Next++);
        if (Next < Parts.Num() + Flats.Num() && Flat.Num()) break;
        int32 Kinds[int32(EPalmBeach::Kinds) + 1] = {};
        for (const FPalmBeachThing& Each : Things) ++Kinds[int32(Each.Kind)];
        UE_LOG(LogTemp, Display, TEXT("PALM_BEACHLIFE done parts=%d shades=%d cabanas=%d towers=%d boats=%d boards=%d nets=%d bins=%d fences=%d sand=%d dropped=%d tris=%d paint_ms=%.0f build_ms=%.0f"), Parts.Num(),
            Kinds[int32(EPalmBeach::Shade)], Kinds[int32(EPalmBeach::Cabana)], Kinds[int32(EPalmBeach::Tower)], Kinds[int32(EPalmBeach::Boat)], Kinds[int32(EPalmBeach::Boards)], Kinds[int32(EPalmBeach::Net)],
            Kinds[int32(EPalmBeach::Bin)], Kinds[int32(EPalmBeach::Fence)], Flat.Num() ? Parts.Num() + Kinds[int32(EPalmBeach::Scuffs)] + Kinds[int32(EPalmBeach::Pale)] + Kinds[int32(EPalmBeach::Dark)] : 0, Dropped, Tris, Took * 1000., Seconds * 1000.);
        Stage = EStage::Stands;
        break;
    }
    default:
        break;
    }
    return Stage == EStage::Stands;
}

void UPalmBeachLife::Turn(float DeltaSeconds)
{
    const UWorld* const World = GetWorld();
    const float Now = PalmCity::Now(World).Hour;
    const bool bDay = IsDay(Now);
    // The other cloth, a mesh a frame, the first time it is wanted.
    if (bWorks)
    {
        if (!Work.IsCompleted()) return;
        if (Next < Order.Num() * 2) { Build(Order[Next / 2], (bWorksDay ? Day : Night) + Next % 2); ++Next; return; }
        bWorks = false;
        bMade[bWorksDay ? 1 : 0] = true;
        UE::Tasks::Launch(UE_SOURCE_LOCATION, [Old = MoveTemp(Stock)]() {});
        Stock.Reset();
    }
    if (!bMade[bDay ? 1 : 0]) { Next = 0; Send(false, bDay); return; }
    LookAt += DeltaSeconds;
    if (LookAt < .5f && Hour >= 0.f) return;
    // The clock was put on by hand, or slept through: then nobody sees it happen.
    const float Gone = Hour < 0.f ? 24.f : FMath::Abs(FMath::Fmod(Now - Hour + 36.f, 24.f) - 12.f);
    const bool bCut = Black.bNow || Gone > .4f;
    LookAt = 0.f;
    Hour = Now;
    const bool bWasFew = bFew;
    bFew = PalmCity::Now(World).Late > (bFew ? .08f : .2f);
    if (bFew != bWasFew) for (const TWeakObjectPtr<UDecalComponent>& Each : Scuffs) if (UDecalComponent* const Decal = Each.Get()) Decal->SetVisibility(!bFew);
    const APlayerController* const PC = World->GetFirstPlayerController();
    FVector Eye;
    FRotator Way;
    float Fov = 0.f;
    const bool bEye = PC && PalmBeachWalk::View(*PC, Eye, Way, Fov);
    int32 Turned = 0, Left = 0;
    Asked += .5f;
    for (FPart& Part : Parts)
    {
        if (Part.bDay == bDay) continue;
        const FVector To3 = Part.At - Eye;
        const bool bSees = bEye && !bCut && Asked < 60.f && To3.SizeSquared2D() < FMath::Square(26000.) && (To3.GetSafeNormal2D() | Way.Vector()) > -.2;
        if (bSees) { ++Left; continue; }
        Part.bDay = bDay;
        ++Turned;
        for (int32 L = Day; L < Layers; ++L) if (UStaticMeshComponent* const Look = Part.Look[L].Get()) Look->SetVisibility((L == Day || L == DaySmall) == bDay);
    }
    if (Left == 0) Asked = 0.f;
    if (Turned) UE_LOG(LogTemp, Display, TEXT("PALM_BEACHLIFE %s hour=%.1f parts=%d left=%d"), bDay ? TEXT("day") : TEXT("night"), Now, Turned, Left);
}

void UPalmBeachLife::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UWorld* const World = GetWorld();
    if (!World || !World->HasBegunPlay()) return;
    if (!CVarBeachLife.GetValueOnGameThread())
    {
        if (Stage != EStage::Waits) { Clear(); UE_LOG(LogTemp, Display, TEXT("PALM_BEACHLIFE off")); }
        return;
    }
    if (bFailed || !PalmMap::Of(World).bLanes) return;
    const bool bMay = Black.Look(World);
    if (Stage == EStage::Stands) { Turn(DeltaSeconds); return; }
    if (!bMay) return;
    if (Stage == EStage::Waits && PalmBeachWalk::StripCount() == 0) return;
    const double Begun = FPlatformTime::Seconds();
    Black.Build([this]() { return Raise(); });
    Seconds += FPlatformTime::Seconds() - Begun;
}
