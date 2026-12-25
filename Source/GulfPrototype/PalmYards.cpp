#include "PalmYards.h"

#include "PalmCityState.h"
#include "PalmMap.h"
#include "PalmPaper.h"
#include "PalmVehicleCabin.h"
#include "PalmYardPaint.h"
#include "PalmYardPlan.h"
#include "CollisionQueryParams.h"
#include "Components/BrushComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/HitResult.h"
#include "Engine/Level.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/UObjectIterator.h"

namespace
{
TAutoConsoleVariable<int32> CVarYards(TEXT("palm.Yards"), 1,
    TEXT("1 = the empty lots behind the long walls are yards with a pool, a ball court, a car park and a garden, and where nothing is built one sees sand, gravel and grass. 0 = the pit and the grey squares of the template."));

const TCHAR* const NewPaint = TEXT("/Game/PalmDetail/M_PalmYard.M_PalmYard");
const TCHAR* const PoolPaint = TEXT("/Game/PalmDetail/M_PalmPool.M_PalmPool");
const TCHAR* const OldPaint = TEXT("/Game/PalmHeat/World/Materials/M_Palm_Solid.M_Palm_Solid");
const TCHAR* const CutPaint = TEXT("/Game/PalmHeat/World/Materials/M_Palm_Masked.M_Palm_Masked");
const TCHAR* const Guests[] = {TEXT("Palmetto"), TEXT("Cabana"), TEXT("Drover"), TEXT("Pico"), TEXT("GladesXL"), TEXT("Meteora")};

constexpr double Over = 240., Pit = -70.;       // cm: what lies that far below the foot of the wall is no pavement
constexpr double Back = 18.;                    // posts and kerbs stand out over the front of a yard by less: all of it stands back, and the pavement is free to its edge
constexpr int32 PlacesAStep = 6, AtOnce = 14000;
// From here to the middle of a part, not to its near end. The wire goes out in its own small pictures long before that, so that nobody sees it come. Its meshes are wide, eleven centimetres: from a car in the street finer ones are only specks.
constexpr float FineFar = 6500.f, WheelFar = 14000.f, PlateFar = 5000.f, WireFar = 8000.f, BushFar = 16000.f, LampFar = 9000.f, PoleFar = 13000.f, WireCell = 44.f;

// 0 by day, 1 when it is night enough for lamps.
float NightOf(const UWorld* World)
{
    return UPalmMapStage::DayRaised(World) ? 0.f : FMath::GetMappedRangeValueClamped(FVector2f(.15f, .6f), FVector2f(0.f, 1.f), PalmCity::Dark(World));
}

int32 LevelsIn(const UWorld& World)
{
    int32 Many = 0;
    for (const ULevel* const Each : World.GetLevels()) Many += Each && Each->bIsVisible ? 1 : 0;
    return Many;
}

// In the packaged game a paint can be on many of a shape at once only when it was made for that.
bool ForMany(const UStaticMesh& Mesh)
{
    for (const FStaticMaterial& Slot : Mesh.GetStaticMaterials()) if (!Slot.MaterialInterface || !Slot.MaterialInterface->GetUsageByFlag(MATUSAGE_InstancedStaticMeshes)) return false;
    return true;
}
}

struct UPalmYards::FStock
{
    struct FMade
    {
        FPalmYardPlan Plan;
        TArray<FPalmYardCast> Large, Fine;
        FPalmYardCast Pool;
        TMap<int32, TArray<FPalmYardCast::FSolid>> Solids;          // by the large piece they go along with
    };
    TArray<FPalmYardLot> Lots;
    TArray<FMade> Made;             // by lot; each is written by one job
    FPalmYardPaint Pictures;
    bool bSquares = false;

    void Make(int32 I)
    {
        FMade& Is = Made[I];
        const double Hand = Lots[I].Hand;
        Is.Plan.Make(Lots[I]);
        // Whoever feels for the ground anywhere near a body has to try each of its boxes, so every yard has a body of its own.
        const auto Stop = [&Is, Hand](int32 With, TConstArrayView<FPalmYardPlan::FSolid> Those)
        {
            if (!Is.Large.IsValidIndex(With)) return;
            for (const FPalmYardPlan::FSolid& S : Those) Is.Solids.FindOrAdd(With).Add({FVector(Hand * S.Middle.X, S.Middle.Y, S.Middle.Z), S.Half, Hand * S.Yaw});
        };
        for (const FPalmYardPlan::FPart& Part : Is.Plan.Parts)
        {
            const int32 First = Is.Large.Num();
            Is.Large.Append(FPalmYardCast::Pieces(Part.Large, bSquares, AtOnce));
            Is.Fine.Append(FPalmYardCast::Pieces(Part.Fine, bSquares, AtOnce));
            Stop(First, Part.Solids);
        }
        Stop(0, Is.Plan.Solids);
        if (Is.Plan.bPool)
        {
            // Round its own middle, for the paint knows its outline from there.
            FPalmYardShape Face;
            Face.Hand = Hand;
            Face.Patch(Is.Plan.Basin.Rim(3., 96), 0., {EPalmStuff::Slabs, 0x2FD0D8, 1.f, 0.f});
            Is.Pool = FPalmYardCast::Of(Face, bSquares);
        }
        for (FPalmYardPlan::FPart& Part : Is.Plan.Parts) Part = FPalmYardPlan::FPart();
    }
};

void UPalmYards::Deinitialize()
{
    Clear();
    Super::Deinitialize();
}

void UPalmYards::Clear()
{
    Wild(false);
    if (IsValid(Holder)) Holder->Destroy();
    Holder = nullptr;
    Skin = Water = Wire = nullptr;
    Wastes.Reset();
    Jobs.Reset();
    Stock.Reset();
    Boards.Reset();
    Were.Reset();
    Find = FPalmYardFind();
    Lots.Reset();
    Lamps.Reset();
    Palms.Reset();
    Bushes.Reset();
    Stage = EStage::Waits;
    Lot = Next = Yards = Cars = Plants = Tris = 0;
    DarkWas = WetWas = RainWas = -1.f;
    Seconds = 0.;
    bPool = false;
}

bool UPalmYards::Look()
{
    UWorld* const World = GetWorld();
    Levels = LevelsIn(*World);
    TMap<const UStaticMesh*, int32> Known;          // 0 nothing to us, 1 the board
    TArray<UStaticMesh*> Trees, Low;
    for (TObjectIterator<UStaticMeshComponent> It; It; ++It)
    {
        UStaticMeshComponent* const Part = *It;
        UStaticMesh* const Mesh = IsValid(Part) && Part->GetWorld() == World && Part->IsRegistered() ? Part->GetStaticMesh().Get() : nullptr;
        if (!Mesh) continue;
        int32* Is = Known.Find(Mesh);
        if (!Is)
        {
            Is = &Known.Add(Mesh, 0);
            const FString Path = Mesh->GetPathName(), Name = Mesh->GetName();
            const double High = Mesh->GetBoundingBox().GetSize().Z;
            if (Name == TEXT("SM_Template_Map_Floor")) *Is = 1;
            else if (Path.Contains(TEXT("/Foliage/")) && Name.Contains(TEXT("Palm")) && !Name.Contains(TEXT("Light")) && !Name.Contains(TEXT("Debris")) && High > 600.) Trees.Add(Mesh);
            else if (Name.Contains(TEXT("Shrub")) && High > 35. && High < 260. && ForMany(*Mesh)) Low.Add(Mesh);
        }
        if (*Is == 1) Boards.Add({Part, Part->Bounds.GetBox()});
    }
    Trees.Sort([](const UStaticMesh& A, const UStaticMesh& B) { return A.GetBoundingBox().GetSize().Z < B.GetBoundingBox().GetSize().Z; });
    Low.Sort([](const UStaticMesh& A, const UStaticMesh& B) { return A.GetFName().LexicalLess(B.GetFName()); });
    for (int32 I = 0; I < FMath::Min(2, Trees.Num()); ++I) Palms.Add(Trees[I]);
    for (int32 I = 0; I < FMath::Min(3, Low.Num()); ++I) Bushes.Add(Low[I * Low.Num() / FMath::Min(3, Low.Num())]);
    return Boards.Num() > 0;
}

// The drawn ground first; where that has no body of its own there may be an unseen one in its place. The unseen walls round a map are none.
bool UPalmYards::Ground(const FVector& At, double& Height) const
{
    TArray<FHitResult> Hits;
    for (const bool bDrawn : {true, false})
    {
        Hits.Reset();
        GetWorld()->LineTraceMultiByObjectType(Hits, At + FVector(0., 0., Over), At + FVector(0., 0., Pit), FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(SCENE_QUERY_STAT(PalmYards), bDrawn));
        for (const FHitResult& Hit : Hits)
        {
            const UPrimitiveComponent* const Is = Hit.GetComponent();
            if (!Is || Is->IsA<UBrushComponent>() || Boards.ContainsByPredicate([Is](const FBoard& B) { return B.Is.Get() == Is; })) continue;
            Height = Hit.ImpactPoint.Z;
            return true;
        }
    }
    // Beside the board there is nothing at all, and no lot either.
    Height = At.Z + Over;
    return !Boards.ContainsByPredicate([&At](const FBoard& B) { return B.Box.IsInsideXY(At); });
}

void UPalmYards::Start()
{
    int32 Odd = 0;
    const TArray<FPalmYardFind::FLot> Found = Find.Lots([this](const FVector& At, double& Height) { return Ground(At, Height); }, Odd);
    UE_LOG(LogTemp, Display, TEXT("PALM_YARDS found lots=%d odd=%d places=%d cells=%d boards=%d palms=%d bushes=%d"), Found.Num(), Odd, Find.Places(), Find.Cells(), Boards.Num(), Palms.Num(), Bushes.Num());
    bNew = LoadObject<UMaterialInterface>(nullptr, NewPaint, nullptr, LOAD_NoWarn | LOAD_Quiet) != nullptr;
    Stock = MakeShared<FStock, ESPMode::ThreadSafe>();
    Stock->bSquares = !bNew;
    for (const FPalmYardFind::FLot& Is : Found)
    {
        const FVector X = Is.Along * Is.Hand;
        FLot& Its = Lots.AddDefaulted_GetRef();
        const FRotator Turn(0., FMath::RadiansToDegrees(FMath::Atan2(X.Y, X.X)), 0.);
        Its.At = FTransform(Turn, Is.Foot + Turn.RotateVector(FVector(0., Back, 0.)));
        Its.Long = Is.Long;
        Its.Hand = Is.Hand;
        FPalmYardLot& New = Stock->Lots.AddDefaulted_GetRef();
        New.Long = Is.Long;
        New.Deep0 = Is.Deep0 - Back;
        New.Slope = Is.Slope;
        New.Hand = Is.Hand;
        New.Seed = Lots.Num();
        UE_LOG(LogTemp, Display, TEXT("PALM_YARDS lot long=%.0f deep=%.0f slope=%.3f hand=%.0f high=%.1f"), Is.Long, Is.Deep0, Is.Slope, Is.Hand, Is.Foot.Z);
    }
    Stock->Made.SetNum(Lots.Num());
    const TSharedPtr<FStock, ESPMode::ThreadSafe> Its = Stock;
    Jobs.Add(UE::Tasks::Launch(UE_SOURCE_LOCATION, [Its]() { Its->Pictures.Paint(); }));
    for (int32 I = 0; I < Lots.Num(); ++I) Jobs.Add(UE::Tasks::Launch(UE_SOURCE_LOCATION, [Its, I]() { Its->Make(I); }));
}

void UPalmYards::Skins()
{
    const auto Picture = [](int32 Side, FPalmYardPaint::FCopies& From, bool bColour)
    {
        UTexture2D* const Is = FPalmPaper::Texture(FIntPoint(Side, Side), From, true);
        From.Empty();
        if (!Is) return Is;
        Is->SRGB = bColour;
        Is->AddressX = Is->AddressY = TextureAddress::TA_Wrap;
        Is->UpdateResource();
        return Is;
    };
    FPalmYardPaint& Drawn = Stock->Pictures;
    if (UMaterialInterface* const Base = bNew ? LoadObject<UMaterialInterface>(nullptr, NewPaint) : nullptr)
    {
        UTexture2D* const Tone = Picture(FPalmYardPaint::Side, Drawn.Tone, false);
        UTexture2D* const Bend = Picture(FPalmYardPaint::Side, Drawn.Bend, false);
        UTexture2D* const Large = Picture(FPalmYardPaint::Side, Drawn.Large, false);
        const auto Coat = [&]()
        {
            UMaterialInstanceDynamic* const Is = UMaterialInstanceDynamic::Create(Base, this);
            if (!Is) return Is;
            Is->SetTextureParameterValue(TEXT("Tone"), Tone);
            Is->SetTextureParameterValue(TEXT("Bend"), Bend);
            Is->SetTextureParameterValue(TEXT("Large"), Large);
            return Is;
        };
        Skin = Coat();
        for (const FBoard& Each : Boards)
        {
            UMaterialInstanceDynamic* const Is = Coat();
            Wastes.Add(Is);
            if (!Is) continue;
            // It knows its place by the measure of the part itself, which is stretched.
            const FVector Size = Each.Is.IsValid() ? Each.Is->GetComponentScale() : FVector::OneVector;
            Is->SetScalarParameterValue(TEXT("Wild"), 1.f);
            Is->SetVectorParameterValue(TEXT("Size"), FLinearColor(float(Size.X), float(Size.Y), 0.f, 0.f));
        }
    }
    else if (UMaterialInterface* const Plain = LoadObject<UMaterialInterface>(nullptr, OldPaint))
    {
        // One flat colour for each square of a small picture. The board gets one for all of it.
        TArray<FColor> Seen;
        for (int32 I = 0; I < 256; ++I) Seen.Add(FPalmYardCast::Square(I));
        Skin = UMaterialInstanceDynamic::Create(Plain, this);
        for (int32 I = 0; I < Boards.Num(); ++I) Wastes.Add(UMaterialInstanceDynamic::Create(Plain, this));
        if (Skin)
        {
            if (UTexture2D* const Squares = FPalmPaper::Texture(FIntPoint(16, 16), {Seen})) Skin->SetTextureParameterValue(TEXT("Albedo"), Squares);
            Skin->SetVectorParameterValue(TEXT("Tint"), FLinearColor(.8f, .8f, .8f));
        }
        TArray<UMaterialInstanceDynamic*> All{Skin.Get()};
        for (const TObjectPtr<UMaterialInstanceDynamic>& Each : Wastes) All.Add(Each.Get());
        for (UMaterialInstanceDynamic* const Each : All)
        {
            if (!Each) continue;
            if (Each != Skin) Each->SetVectorParameterValue(TEXT("Tint"), FLinearColor(.36f, .30f, .20f));
            Each->SetVectorParameterValue(TEXT("Glow"), FLinearColor::Black);
            Each->SetScalarParameterValue(TEXT("Roughness"), .82f);
            Each->SetScalarParameterValue(TEXT("Metallic"), 0.f);
            Each->SetScalarParameterValue(TEXT("UseSurfaceMask"), 0.f);
        }
    }
    if (UMaterialInterface* const Deep = LoadObject<UMaterialInterface>(nullptr, PoolPaint, nullptr, LOAD_NoWarn | LOAD_Quiet))
    {
        bPool = true;
        Water = UMaterialInstanceDynamic::Create(Deep, this);
        const FPalmYardPool Is;
        const float Hand = Lots.Num() ? float(Lots[0].Hand) : -1.f;
        const auto Set = [this, Hand](const TCHAR* Name, const FVector& V) { Water->SetVectorParameterValue(Name, FLinearColor(Hand * float(V.X), float(V.Y), float(V.Z), 1.f)); };
        if (Water)
        {
            Water->SetTextureParameterValue(TEXT("Ripple"), Picture(FPalmYardPaint::RippleSide, Drawn.Ripple, false));
            Set(TEXT("RoundA"), Is.A);
            Set(TEXT("RoundB"), Is.B);
            Set(TEXT("RoundC"), Is.C);
            Set(TEXT("LampA"), Is.LampA);
            Set(TEXT("LampB"), Is.LampB);
            Water->SetVectorParameterValue(TEXT("Body"), FLinearColor(.07f, .46f, .57f));      // the paint of its walls
            Water->SetVectorParameterValue(TEXT("Keel"), FLinearColor(float(Is.Keel.X), float(Is.Keel.Y), Hand * float(Is.Keel.Z), Hand * float(Is.Keel.W)));
        }
    }
    else if (UMaterialInterface* const Plain = LoadObject<UMaterialInterface>(nullptr, OldPaint))
    {
        Water = UMaterialInstanceDynamic::Create(Plain, this);
        if (Water)
        {
            Water->SetVectorParameterValue(TEXT("Tint"), FLinearColor(.02f, .42f, .47f));
            Water->SetScalarParameterValue(TEXT("Roughness"), .07f);
            Water->SetScalarParameterValue(TEXT("Metallic"), 0.f);
            Water->SetScalarParameterValue(TEXT("UseSurfaceMask"), 0.f);
            Water->SetVectorParameterValue(TEXT("Glow"), FLinearColor::Black);
        }
    }
    if (UMaterialInterface* const Cut = LoadObject<UMaterialInterface>(nullptr, CutPaint))
    {
        Wire = UMaterialInstanceDynamic::Create(Cut, this);
        if (Wire)
        {
            Wire->SetTextureParameterValue(TEXT("Albedo"), Picture(FPalmYardPaint::NetSide, Drawn.Net, true));
            Wire->SetVectorParameterValue(TEXT("Tint"), FLinearColor(.78f, .80f, .81f, 1.f));
            Wire->SetVectorParameterValue(TEXT("Glow"), FLinearColor::Black);
            Wire->SetScalarParameterValue(TEXT("Roughness"), .5f);
            Wire->SetScalarParameterValue(TEXT("Metallic"), 0.f);      // zinc gone dull: bright metal is black against the sun
            Wire->SetScalarParameterValue(TEXT("Opacity"), 1.f);
            Wire->SetScalarParameterValue(TEXT("UseSurfaceMask"), 0.f);
        }
    }
}

UStaticMeshComponent* UPalmYards::Put(UStaticMesh* Mesh, const FTransform& At, float Far, bool bShade, bool bSolid)
{
    if (!Mesh || !IsValid(Holder)) return nullptr;
    UStaticMeshComponent* const Part = NewObject<UStaticMeshComponent>(Holder, NAME_None, RF_Transient);
    Holder->AddInstanceComponent(Part);
    Part->SetMobility(EComponentMobility::Movable);
    Part->SetStaticMesh(Mesh);
    if (bSolid) Part->SetCollisionProfileName(TEXT("BlockAll")); else Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Part->SetGenerateOverlapEvents(false);
    Part->SetCanEverAffectNavigation(false);
    Part->SetCastShadow(bShade);
    Part->SetReceivesDecals(false);
    // The light that comes back from the street, and the pictures in the paint of the cars, know the streets alone.
    Part->SetVisibleInRayTracing(false);
    Part->bAffectDistanceFieldLighting = false;
    Part->bAffectDynamicIndirectLighting = false;
    Part->SetupAttachment(Holder->GetRootComponent());
    Part->SetRelativeTransform(At);
    if (Far > 0.f) Part->SetCullDistance(Far);
    Part->RegisterComponent();
    return Part;
}

// A car of the fleet that nobody drives: its shell, its doors and wheels, and none of what makes one go.
void UPalmYards::Park(int32 Which, const FTransform& At)
{
    const FPalmPackRow* const Is = PalmVehicleCabin::FindPackRow(Guests[Which % UE_ARRAY_COUNT(Guests)]);
    if (!Is) return;
    const FString Prefix = FString(Is->MeshPrefix) + TEXT("_");
    UMaterialInterface* const Paint = LoadObject<UMaterialInterface>(nullptr, Is->Paint, nullptr, LOAD_NoWarn | LOAD_Quiet);
    const struct { const TCHAR* Name; FVector Offset; bool bPainted; } Pieces[] = {{TEXT("Cabin"), FVector::ZeroVector, true}, {TEXT("Door_L"), Is->LeftHinge, true}, {TEXT("Door_R"), Is->RightHinge, true},
        {TEXT("Wheel_FL"), Is->WheelFL, false}, {TEXT("Wheel_FR"), Is->WheelFR, false}, {TEXT("Wheel_RL"), Is->WheelRL, false}, {TEXT("Wheel_RR"), Is->WheelRR, false}};
    constexpr float Turned[] = { -16.f, 3.f, 18.f, -11.f, 14.f };           // hardly anybody turns his front wheels straight when he has parked
    for (const auto& Piece : Pieces)
    {
        const bool bFront = FCString::Strncmp(Piece.Name, TEXT("Wheel_F"), 7) == 0;
        UStaticMesh* const Mesh = LoadObject<UStaticMesh>(nullptr, *(Prefix + Piece.Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
        UStaticMeshComponent* const Part = Put(Mesh, FTransform(FRotator(0., bFront ? 180. + Turned[Cars % UE_ARRAY_COUNT(Turned)] : 180., 0.), Piece.Offset) * At, Piece.bPainted ? 0.f : WheelFar, Piece.bPainted);
        if (!Part) return;
        Part->SetEvaluateWorldPositionOffset(false);
        for (int32 Slot = 0; Paint && Piece.bPainted && Slot < Part->GetNumMaterials(); ++Slot)
            if (const UMaterialInterface* const Now = Part->GetMaterial(Slot); Now && Now->GetMaterial() == Paint->GetMaterial()) Part->SetMaterial(Slot, Paint);
    }
    // The number plate, as every other car of the fleet has one.
    for (const TCHAR* const Extra : Is->Extras)
        if (UStaticMeshComponent* const Part = Put(LoadObject<UStaticMesh>(nullptr, *(Prefix + Extra), nullptr, LOAD_NoWarn | LOAD_Quiet), FTransform(FRotator(0., 180., 0.)) * At, PlateFar, false))
            Part->SetEvaluateWorldPositionOffset(false);
    ++Cars;
}

// Those of the map itself, as many of a kind as one part.
void UPalmYards::Grow(TConstArrayView<TObjectPtr<UStaticMesh>> Kinds, bool bPalm)
{
    const FLot& Its = Lots[Lot];
    TArray<TArray<FTransform>> At;
    At.SetNum(Kinds.Num());
    int32 K = 0;
    for (const FPalmYardPlan::FPlant& Plant : Stock->Made[Lot].Plan.Plants)
    {
        if (Plant.bPalm != bPalm || Kinds.Num() == 0) continue;
        const int32 Kind = K++ % Kinds.Num();
        const FBox Box = Kinds[Kind]->GetBoundingBox();
        double Scale = Plant.High / FMath::Max(1., Box.GetSize().Z);
        // One by the wall is no wider than there is room for, or its twigs come out of that on the side of the street. It is 20 thick.
        const double Wide = FMath::Max(FMath::Max(-Box.Min.X, Box.Max.X), FMath::Max(-Box.Min.Y, Box.Max.Y));
        if (!bPalm) Scale = FMath::Min(Scale, FMath::Max(20., Stock->Lots[Lot].Deep(Plant.At.X) - Plant.At.Y + 10.) / FMath::Max(1., Wide));
        // Their roots go a hand's breadth into the ground.
        At[Kind].Add(FTransform(FRotator(0., Plant.Yaw, 0.), FVector(Its.Hand * Plant.At.X, Plant.At.Y, Plant.At.Z - Box.Min.Z * Scale - (bPalm ? 8. : 3.)), FVector(Scale)) * Its.At);
    }
    for (int32 I = 0; I < Kinds.Num(); ++I)
    {
        if (At[I].Num() == 0) continue;
        Plants += At[I].Num();
        if (!ForMany(*Kinds[I]))
        {
            // The map has these one by one, and so do we.
            for (const FTransform& Each : At[I])
                if (UStaticMeshComponent* const One = Put(Kinds[I], Each, bPalm ? 0.f : BushFar, bPalm))
                {
                    One->SetWorldPositionOffsetDisableDistance(4500);
                    One->ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Static;        // as below
                    One->MarkRenderStateDirty();
                }
            continue;
        }
        // They have coarser shapes for far away; this sort of part picks them by the group.
        auto* const Part = NewObject<UHierarchicalInstancedStaticMeshComponent>(Holder, NAME_None, RF_Transient);
        Holder->AddInstanceComponent(Part);
        Part->SetMobility(EComponentMobility::Movable);
        Part->SetCanEverAffectNavigation(false);
        Part->SetStaticMesh(Kinds[I]);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetGenerateOverlapEvents(false);
        Part->SetCastShadow(bPalm);
        Part->SetReceivesDecals(false);
        Part->SetVisibleInRayTracing(false);
        Part->bAffectDistanceFieldLighting = false;
        Part->bAffectDynamicIndirectLighting = false;
        Part->SetupAttachment(Holder->GetRootComponent());
        Part->SetWorldPositionOffsetDisableDistance(4500);
        Part->ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Static;     // the wind in the leaves does not draw the shadow anew
        if (!bPalm) Part->SetCullDistances(int32(BushFar * .8f), int32(BushFar));
        Part->AddInstances(At[I], false, true);
        Part->RegisterComponent();
    }
}

bool UPalmYards::Raise()
{
    if (!Stock->Made.IsValidIndex(Lot) || !IsValid(Holder)) return true;
    FStock::FMade& Made = Stock->Made[Lot];
    const FTransform At = Lots[Lot].At;
    const double Hand = Lots[Lot].Hand;
    const auto Its = [&](const FVector& P, double Yaw) { return FTransform(FRotator(0., Hand > 0. ? Yaw : 180. - Yaw, 0.), FVector(Hand * P.X, P.Y, P.Z)) * At; };
    const int32 Now = Next++;
    PalmCity::Did(TEXT("yard piece"));
    if (Now == 0)
    {
        if (Made.Large.Num() == 0) { ++Lot; Next = 0; return false; }
        Yards += Made.Plan.Yards;
    }
    int32 I = Now;
    if (I < Made.Large.Num())
    {
        // What bodies bump into goes along with the first piece of a yard.
        const TArray<FPalmYardCast::FSolid>* const Stops = Made.Solids.Find(I);
        Put(Made.Large[I].Mesh(this, Skin, Stops ? TConstArrayView<FPalmYardCast::FSolid>(*Stops) : TConstArrayView<FPalmYardCast::FSolid>()), At, 0.f, true, Stops != nullptr);
        Tris += Made.Large[I].Tris;
        return false;
    }
    I -= Made.Large.Num();
    if (I < Made.Fine.Num()) { Put(Made.Fine[I].Mesh(this, Skin), At, FineFar, false); Tris += Made.Fine[I].Tris; return false; }
    I -= Made.Fine.Num();
    if (I < Made.Plan.Cars.Num()) { const FPalmYardPlan::FCar& Car = Made.Plan.Cars[I]; Park(Car.Which, Its(Car.At, Car.Yaw)); return false; }

    // The rest is quickly done: the water, the wire, the lamps and what grows.
    if (Made.Plan.bPool && Water) { Put(Made.Pool.Mesh(this, Water), FTransform(FVector(Hand * Made.Plan.Pool.X, Made.Plan.Pool.Y, Made.Plan.Pool.Z)) * At, 0.f, false); Tris += Made.Pool.Tris; }
    if (Wire && Made.Plan.Nets.Num())
    {
        FPalmTiny Mesh;
        for (const FPalmYardPlan::FNet& Net : Made.Plan.Nets)
        {
            const FVector A(Hand * Net.From.X, Net.From.Y, Net.Low), B(Hand * Net.To.X, Net.To.Y, Net.Low), Up(0., 0., Net.High - Net.Low);
            const float Wide = float((B - A).Size() / WireCell), High = float(Up.Z / WireCell);
            const int32 First = Mesh.Tris.Num();
            Mesh.Quad(A + Up, B + Up, B, A, 0);
            for (int32 T = First; T < Mesh.Tris.Num(); ++T) for (FVector2f& Uv : Mesh.Tris[T].Uv) Uv = FVector2f(Uv.X * Wide, Uv.Y * High);
        }
        UMaterialInterface* const Slot = Wire;
        Put(Mesh.Make(this, MakeArrayView(&Slot, 1), !Wire->IsTwoSided()), At, WireFar, false);
    }
    Grow(Palms, true);
    Grow(Bushes, false);
    for (const FPalmYardPlan::FGlow& Glow : Made.Plan.Lights)
    {
        // Each lights its own corner, throws no shadow and goes out from afar.
        const bool bSpot = !Glow.To.Equals(Glow.At, 1.);
        UPointLightComponent* Lamp = nullptr;
        if (bSpot)
        {
            USpotLightComponent* const Down = NewObject<USpotLightComponent>(Holder, NAME_None, RF_Transient);
            Down->SetInnerConeAngle(34.f);
            Down->SetOuterConeAngle(66.f);
            Lamp = Down;
        }
        else Lamp = NewObject<UPointLightComponent>(Holder, NAME_None, RF_Transient);
        Holder->AddInstanceComponent(Lamp);
        Lamp->SetMobility(EComponentMobility::Movable);
        Lamp->SetupAttachment(Holder->GetRootComponent());
        const FVector From = Its(Glow.At, 0.).GetLocation();
        Lamp->SetRelativeLocationAndRotation(From, bSpot ? (Its(Glow.To, 0.).GetLocation() - From).Rotation() : FRotator::ZeroRotator);
        Lamp->SetIntensityUnits(ELightUnits::Candelas);
        Lamp->SetIntensity(0.f);
        Lamp->SetLightColor(FColor(uint8(Glow.Hex >> 16), uint8(Glow.Hex >> 8), uint8(Glow.Hex)));
        Lamp->SetAttenuationRadius(float(Glow.Reach));
        Lamp->SetSourceRadius(bSpot ? 14.f : 40.f);
        Lamp->SetSpecularScale(bSpot ? .6f : .1f);
        Lamp->SetCastShadows(false);
        Lamp->MaxDrawDistance = bSpot ? PoleFar : LampFar;      // from over the wall the car park is ninety metres off, and black without its lamp
        Lamp->MaxDistanceFadeRange = 2000.f;
        Lamp->SetVisibility(false);
        Lamp->RegisterComponent();
        FLamp& Mine = Lamps.AddDefaulted_GetRef();
        Mine.Is = Lamp;
        Mine.Power = float(Glow.Power);
    }
    ++Lot;
    Next = 0;
    return false;
}

bool UPalmYards::Step()
{
    switch (Stage)
    {
    case EStage::Waits:
        Clear();
        ++Tries;
        if (!Look())
        {
            UE_LOG(LogTemp, Display, TEXT("PALM_YARDS none: this map has no such board"));
            Stage = EStage::Stands;
            return true;
        }
        Stage = EStage::Feels;
        return false;
    case EStage::Feels:
        if (!Find.Feel(PlacesAStep, [this](const FVector& At, double& Height) { return Ground(At, Height); })) return false;
        Start();
        Stage = EStage::Plans;
        return true;
    case EStage::Plans:
        for (const UE::Tasks::FTask& Each : Jobs) if (!Each.IsCompleted()) return true;
        Jobs.Reset();
        Holder = PalmTinyHolder(*GetWorld());
        Skins();
        Wild(true);
        Stage = EStage::Builds;
        return false;
    case EStage::Builds:
        if (!Raise()) return false;
        Stock.Reset();
        Stage = EStage::Stands;
        bShown = true;
        Light();
        UE_LOG(LogTemp, Display, TEXT("PALM_YARDS done yards=%d cells=%d cars=%d tris=%d plants=%d paint=%s pool=%s ms=%.1f"), Yards, Find.Cells(), Cars, Tris, Plants, bNew ? TEXT("new") : TEXT("old"), bPool ? TEXT("new") : TEXT("old"), Seconds * 1000.);
        return true;
    default:
        return true;
    }
}

void UPalmYards::Wild(bool bOurs)
{
    if (bOurs && Were.Num() == 0)
        for (const FBoard& Each : Boards) Were.Add(Each.Is.IsValid() && Each.Is->OverrideMaterials.IsValidIndex(0) ? Each.Is->OverrideMaterials[0].Get() : nullptr);
    for (int32 I = 0; I < Boards.Num(); ++I)
        if (UStaticMeshComponent* const Part = Boards[I].Is.Get())
        {
            UMaterialInstanceDynamic* const Ours = Wastes.IsValidIndex(I) ? Wastes[I].Get() : nullptr;
            if (!Ours) continue;
            if (bOurs) Part->SetMaterial(0, Ours);
            else if (Were.IsValidIndex(I) && Part->GetMaterial(0) == Ours) Part->SetMaterial(0, Were[I]);
        }
}

void UPalmYards::Show(bool bShow)
{
    bShown = bShow;
    if (IsValid(Holder))
    {
        Holder->SetActorHiddenInGame(!bShow);
        Holder->SetActorEnableCollision(bShow);
    }
    Wild(bShow);
    DarkWas = -1.f;
    if (bShow) Light();
    else for (const FLamp& Each : Lamps) if (UPointLightComponent* const Lamp = Each.Is.Get()) Lamp->SetVisibility(false);
    UE_LOG(LogTemp, Display, TEXT("PALM_YARDS on=%d yards=%d"), bShow ? 1 : 0, Yards);
}

void UPalmYards::Light()
{
    const UWorld* const World = GetWorld();
    const FPalmCityState& City = PalmCity::Now(World);
    const float Dark = NightOf(World), Wet = City.Wet, Rain = City.Rain;
    if (FMath::Abs(Dark - DarkWas) < .02f && FMath::Abs(Wet - WetWas) < .02f && FMath::Abs(Rain - RainWas) < .04f) return;
    DarkWas = Dark;
    WetWas = Wet;
    RainWas = Rain;
    TArray<UMaterialInstanceDynamic*, TInlineAllocator<4>> All{Skin.Get()};
    for (const TObjectPtr<UMaterialInstanceDynamic>& Each : Wastes) All.Add(Each.Get());
    for (UMaterialInstanceDynamic* const Each : All)
    {
        if (!Each) continue;
        if (!bNew) { Each->SetScalarParameterValue(TEXT("Roughness"), FMath::Lerp(.82f, .42f, Wet)); continue; }
        Each->SetScalarParameterValue(TEXT("Wet"), Wet);
        if (Each == Skin) Each->SetScalarParameterValue(TEXT("Lamps"), 7.f * Dark);
    }
    for (const FLamp& Each : Lamps)
        if (UPointLightComponent* const Lamp = Each.Is.Get())
        {
            if (Lamp->IsVisible() != (Dark > .02f)) Lamp->SetVisibility(Dark > .02f);
            Lamp->SetIntensity(Each.Power * Dark);
        }
    if (!Water) return;
    if (bPool) { Water->SetScalarParameterValue(TEXT("Night"), Dark); Water->SetScalarParameterValue(TEXT("Rain"), Rain); }
    else Water->SetVectorParameterValue(TEXT("Glow"), FLinearColor(.05f, .75f, .72f) * (.9f * Dark));
}

void UPalmYards::Keep()
{
    UWorld* const World = GetWorld();
    const double Now = FPlatformTime::Seconds();
    if (Now < LooksAt) return;
    LooksAt = Now + (PalmCity::Now(World).Late > .2f ? .6 : .25);
    Light();
    // Another part of the map has come in: the board may be a new one.
    if (const int32 Many = LevelsIn(*World); Many != Levels)
    {
        Levels = Many;
        if (Boards.ContainsByPredicate([](const FBoard& B) { return !B.Is.IsValid(); }) || (Lots.Num() == 0 && Tries < 4)) Stage = EStage::Waits;
    }
}

void UPalmYards::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UWorld* const World = GetWorld();
    if (!World || !World->HasBegunPlay() || !PalmMap::Of(World).bLanes) return;
    const bool bOn = CVarYards.GetValueOnGameThread() != 0;
    if (Stage == EStage::Stands && Boards.Num() && bOn != bShown) Show(bOn);
    if (!bOn)
    {
        if (Stage != EStage::Waits && Stage != EStage::Stands) Clear();
        return;
    }
    if (Stage == EStage::Stands) { Keep(); return; }
    if (!Black.Look(World) || !Black.bGround) return;
    const double From = FPlatformTime::Seconds();
    Black.Build([this]() { return Step(); });
    Seconds += FPlatformTime::Seconds() - From;
}
