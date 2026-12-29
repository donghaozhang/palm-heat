#include "PalmShopFronts.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "PalmArmory.h"

#include "PalmCityState.h"
#include "PalmFrontage.h"
#include "PalmMap.h"
#include "PalmPaper.h"
#include "PalmWestEnd.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureCube.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MeshDescription.h"
#include "TextureResource.h"

namespace
{
TAutoConsoleVariable<int32> CVarShopFronts(TEXT("palm.ShopFronts"), 1, TEXT("1 = the small shops behind the hotels have goods in lit windows, fronts and awnings by the quarter, things on the pavement and opening hours. 0 = the windows of the map, all alike."));
TAutoConsoleVariable<int32> CVarShopFine(TEXT("palm.ShopFronts.Fine"), 1, TEXT("1 = their awnings are sewn cloth on iron frames, their doors have bars and hinges, and the wall between two of them is clad, over the windows that are painted on it. 0 = as before."));
TAutoConsoleVariable<float> CVarShopGlow(TEXT("palm.ShopFronts.Glow"), 1.f, TEXT("How bright it is in the windows of the small shops."));
TAutoConsoleVariable<int32> CVarShopLights(TEXT("palm.ShopFronts.Lights"), 2, TEXT("How many of the nearest open shops light the pavement at night with a real lamp, without shadows, 0 to 4."));
TAutoConsoleVariable<int32> CVarShopPools(TEXT("palm.ShopFronts.Pools"), 9, TEXT("Before how many more of them, of those one sees down the street, a card shines on the pavement instead, 0 to 12. With palm.ShopFronts.Fine 0 it is the nearest, and no more than 5."));

constexpr int32 RoomWide = 256, RoomMips = 5;
const TCHAR* const PaintPaths[] = {TEXT("/Game/PalmHeat/World/Materials/M_Palm_Solid.M_Palm_Solid"), TEXT("/Game/PalmHeat/World/Materials/M_Palm_Masked.M_Palm_Masked")};

struct FPaneRow { int32 Role; const TCHAR* Path; };
// Role 21: the paint of a room behind a pane.
const FPaneRow PaneRows[] = {
#define PALM_DRESS_PART(Role, Path) {Role, TEXT(Path)},
#include "PalmMapBeach_Dress.inl"
    {-1, nullptr}};

// When a trade opens and shuts, beyond 24 for the small hours.
struct FHoursRow { float From, To; };
const FHoursRow HoursRows[PalmShopArt::Trades] = {{0.f, 48.f}, {6.f, 26.f}, {10.f, 24.5f}, {9.f, 22.8f}, {10.f, 26.f}, {10.f, 22.8f}, {5.f, 20.5f}, {6.f, 22.5f}, {10.f, 24.5f}, {9.f, 23.f}, {7.f, 20.f}, {11.f, 26.f}, {11.f, 27.f}, {9.f, 19.f}, {8.f, 23.f}, {9.f, 22.5f}};
/**
 * What stood wholly behind something is drawn a frame late. After a post had gone by close to the camera the room of a shop and what is in its window were missing for so
 * long, and one saw the house behind. So they count as big as the front they belong to: where any of that is seen, they are drawn.
 */
void AsFront(UStaticMesh* Mesh)
{
    using namespace PalmShopShapes;
    if (Mesh) Mesh->SetExtendedBounds(FBoxSphereBounds(Mesh->GetBoundingBox() + FBox(FVector(0., -Half, 0.), FVector(Reach, Half, Ceiling + 190.))));
}

/** Which of the hems hangs from its awning. */
int32 HemOf(const PalmShopShapes::FShop& Is) { return Is.Quarter % PalmShopShapes::Quarters * PalmShopShapes::Coats + PalmShopShapes::CoatOf(Is.Seed); }

bool IsOpen(int32 Trade, bool bEarly, float Hour)
{
    const FHoursRow& Row = HoursRows[Trade % PalmShopArt::Trades];
    if (Row.To >= 48.f) return true;
    const float To = Row.To - (bEarly ? 1.f : 0.f);
    return (Hour >= Row.From && Hour < To) || Hour + 24.f < To;
}
// 0 by day, 1 when it is night enough for lamps.
float NightOf(const UWorld* World)
{
    return UPalmMapStage::DayRaised(World) ? 0.f : FMath::GetMappedRangeValueClamped(FVector2f(.15f, .6f), FVector2f(0.f, 1.f), PalmCity::Dark(World));
}

// The six faces of a room one after the other, whole and in ever smaller copies. Few copies: where two walls meet the paint asks for the smallest there is, and that is
// seen as a line.
using FRoomCopies = TStaticArray<TArray<FColor>, RoomMips>;
FRoomCopies RoomCopies(int32 Trade)
{
    TArray<FPalmPicture> Faces;
    PalmShopArt::Room(Trade, RoomWide, Faces);
    FRoomCopies Is;
    if (Faces.Num() != 6) return Is;
    for (const FPalmPicture& Face : Faces)
    {
        const TArray<TArray<FColor>> Copies = Face.Copies();
        for (int32 M = 0; M < RoomMips; ++M) Is[M].Append(Copies[M]);
    }
    return Is;
}

UTextureCube* RoomTexture(const FRoomCopies& Copies)
{
    UTextureCube* const Made = Copies[0].Num() ? UTextureCube::CreateTransient(RoomWide, RoomWide, PF_B8G8R8A8) : nullptr;
    if (!Made || !Made->GetPlatformData() || Made->GetPlatformData()->Mips.Num() < 1) return nullptr;
    Made->SRGB = true;
    Made->NeverStream = true;
    Made->Filter = TextureFilter::TF_Trilinear;
    for (int32 M = 0; M < RoomMips; ++M)
    {
        const int32 Wide = RoomWide >> M;
        if (M > 0) Made->GetPlatformData()->Mips.Add(new FTexture2DMipMap(Wide, Wide, 1));
        FTexture2DMipMap& Mip = Made->GetPlatformData()->Mips[M];
        const int64 Size = int64(Copies[M].Num()) * sizeof(FColor);
        void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
        if (M > 0) Data = Mip.BulkData.Realloc(Size);
        FMemory::Memcpy(Data, Copies[M].GetData(), Size);
        Mip.BulkData.Unlock();
    }
    Made->UpdateResource();
    return Made;
}
}

struct UPalmShopFronts::FStock
{
    FPalmLetters Letters;
    TArray<TArray<FColor>> Picture;
    FRoomCopies Rooms[PalmShopArt::Trades];
    TArray<FPalmCast> Fronts, Goods;        // by shop; by trade and door
    TArray<TArray<FBox>> Bodies;            // by shop: what one bumps into
    FPalmCast Pane, Pole, Hems[PalmShopShapes::Quarters * PalmShopShapes::Coats];
    FVector2D Hangs[PalmShopShapes::Quarters * PalmShopShapes::Coats];
    double Took = 0.;
};

UPalmShopFronts::ELamp UPalmShopFronts::LampOf(int32 Trade)
{
    // The kitchens, the bottles, the records, the bread and the flowers have warm lamps, the games coloured ones, the others tubes.
    return Trade == 12 ? Violet : Trade == 1 || Trade == 4 || Trade == 7 || Trade == 8 || Trade == 11 || Trade == 14 ? Warm : Cold;
}

bool UPalmShopFronts::IsWanted()
{
    if (!CVarShopFronts.GetValueOnGameThread() || bFailed) return false;
    if (!bLooked)
    {
        bLooked = true;
        for (const TCHAR* const Path : PaintPaths) Base.Add(LoadObject<UMaterialInterface>(nullptr, Path));
        const TCHAR* Room = nullptr;
        for (const FPaneRow& Row : PaneRows) if (Row.Role == 21) Room = Row.Path;
        Base.Add(Room ? LoadObject<UMaterialInterface>(nullptr, Room) : nullptr);
        Base.Add(LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmDetail/M_PalmAwning.M_PalmAwning"), nullptr, LOAD_NoWarn | LOAD_Quiet));
        bFailed = !Base[0] || !Base[1] || !Base[2];
        if (bFailed) UE_LOG(LogTemp, Display, TEXT("PALM_SHOPFRONTS no paint solid=%d cut=%d room=%d, the old windows stay"), Base[0] ? 1 : 0, Base[1] ? 1 : 0, Base[2] ? 1 : 0);
    }
    return !bFailed;
}

void UPalmShopFronts::Deinitialize()
{
    Holder = nullptr;       // it goes with the world, and so do they
    Clear();
    Super::Deinitialize();
}

void UPalmShopFronts::Clear()
{
    Counter.Reset();
    if (IsValid(Holder)) Holder->Destroy();
    Holder = nullptr;
    Kept.Reset();
    Inside.Reset();
    Street.Reset();
    Rooms.Reset();
    Windows.Reset();
    Shells.Reset();
    Hems.Reset();
    Hangs.Reset();
    Cloth = nullptr;
    Pane = Pole = nullptr;
    Stock.Reset();          // the background keeps its own hold on it
    Work = UE::Tasks::FTask();
    Shops.Reset();
    Order.Reset();
    Throws.Reset();
    Best.Reset();
    Stage = EStage::Waits;
    Next = Turn = Changed = Tris = Close = 0;
    Shown = -1.f;
    WetShown = 0.f;
    GustShown = -1.f;
    ChooseAt = Seconds = Took = 0.;
}

bool UPalmShopFronts::Start()
{
    const UPalmWestEnd* const West = GetWorld()->GetSubsystem<UPalmWestEnd>();
    if (!West || West->Sites().Num() == 0 || West->Raised() == Seen) return false;
    Seen = West->Raised();
    bFine = CVarShopFine.GetValueOnGameThread() != 0;
    Holder = PalmTinyHolder(*GetWorld());
    if (!Holder) return false;
    Stock = MakeShared<FStock, ESPMode::ThreadSafe>();
    FPalmLetters& Letters = Stock->Letters;
    Letters.Wide = 512;
    Letters.High = 64;
    for (const TCHAR* const Each : PalmShopArt::Words()) Letters.Words.Add(Each);
    PalmCity::Did(TEXT("shop words"));
    if (!FPalmPaper::Letters(*GetWorld(), PalmShopArt::Words(), FIntPoint(Letters.Wide, Letters.High), Letters.Ink))
    {
        // Without a picture there is nobody to see them, either.
        UE_LOG(LogTemp, Display, TEXT("PALM_SHOPFRONTS no words, the old windows stay"));
        Clear();
        bFailed = true;
        return false;
    }
    TArray<PalmShopShapes::FShop> All;
    TArray<float> Gaps;
    const bool bSurvey = FParse::Param(FCommandLine::Get(), TEXT("PalmShopSurvey"));
    for (const FPalmShopSite& Site : West->Sites())
    {
        FShopAt& Shop = Shops.AddDefaulted_GetRef();
        Shop.At = Site.At;
        Shop.Is.Trade = Site.Trade;
        Shop.Is.Quarter = Site.Quarter;
        Shop.Is.Seed = Site.Row;
        Shop.Is.bDoorLeft = Site.Row % 2 == 1;
        Shop.Is.bShut = Site.Lot == 0;
        Shop.Is.bFine = bFine;
        Shop.bEarly = Site.Lot == 1 || Site.Lot == 4;
        Shop.Gap = Site.Gap;
        if (bSurvey)
        {
            const FVector BaseAt = Site.At.GetLocation();
            UE_LOG(LogTemp, Display, TEXT("PALM_SHOP_SITE trade=%d row=%d lot=%d left=%d at=%.2f,%.2f,%.2f yaw=%.1f"),
                Site.Trade, Site.Row, Site.Lot, int(Shop.Is.bDoorLeft), BaseAt.X, BaseAt.Y, BaseAt.Z, Site.At.Rotator().Yaw);
        }
        Order.Add(Shops.Num() - 1);
        All.Add(Shop.Is);
        Gaps.Add(Shop.Gap);
    }
    const APlayerController* const PC = GetWorld()->GetFirstPlayerController();
    const FVector Near = PC && PC->GetPawn() ? PC->GetPawn()->GetActorLocation() : PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
    Order.Sort([this, &Near](int32 A, int32 B) { return FVector::DistSquared2D(Shops[A].At.GetLocation(), Near) < FVector::DistSquared2D(Shops[B].At.GetLocation(), Near); });

    Work = UE::Tasks::Launch(UE_SOURCE_LOCATION, [Into = Stock, All = MoveTemp(All), Gaps = MoveTemp(Gaps)]()
    {
        const double From = FPlatformTime::Seconds();
        Into->Letters.Measure();
        {
            FPalmPicture Whole;
            PalmShopArt::Paint(Whole, Into->Letters);
            Into->Picture = Whole.Copies();
        }
        Into->Goods.SetNum(PalmShopArt::Trades * 2);
        for (int32 I = 0; I < All.Num(); ++I)
        {
            const PalmShopShapes::FShop& Is = All[I];
            FPalmModel Model;
            PalmShopShapes::Front(Model, Is);
            const int32 Loose = Model.Faces.Num();
            PalmShopShapes::Outside(Model, Is);
            if (Gaps[I] > 0.f)
            {
                Model.Origin = FVector(PalmShopShapes::Half + 6., 0., 0.);
                PalmShopShapes::Gap(Model, Is.Quarter, Gaps[I], Is.Seed, Is.bFine);
            }
            Into->Fronts.Add(FPalmCast::Of(Model));
            // The house is one block, door and glass and all; before it whatever is put out.
            TArray<FBox>& Body = Into->Bodies.Add_GetRef(Model.Solids(Loose));
            Body.Emplace(FVector(0., -PalmShopShapes::Half, 0.), FVector(90., PalmShopShapes::Half, 310.));
            const int32 Kind = Is.Trade * 2 + (Is.bDoorLeft ? 1 : 0);
            if (!Is.bShut && Into->Rooms[Is.Trade][0].Num() == 0) Into->Rooms[Is.Trade] = RoomCopies(Is.Trade);
            if (Is.bShut || Into->Goods[Kind].Tris > 0) continue;
            FPalmModel Goods;
            PalmShopShapes::Goods(Goods, Is);
            Into->Goods[Kind] = FPalmCast::Of(Goods);
        }
        for (int32 Q = 0; Q < PalmShopShapes::Quarters * PalmShopShapes::Coats && All.Num() && All[0].bFine; ++Q)
        {
            // Only what somebody wears.
            if (!All.ContainsByPredicate([Q](const PalmShopShapes::FShop& Is) { return HemOf(Is) == Q; })) continue;
            FPalmModel Hem;
            if (PalmShopShapes::Hem(Hem, Q / PalmShopShapes::Coats, Q % PalmShopShapes::Coats, Into->Hangs[Q].X, Into->Hangs[Q].Y)) Into->Hems[Q] = FPalmCast::Of(Hem);
        }
        FPalmModel Pole;
        PalmShopShapes::Pole(Pole);
        Into->Pole = FPalmCast::Of(Pole);
        // The room is looked up by the way its pane lies: one sheet, its picture upright.
        FPalmModel Pane;
        Pane.Quad(FVector(-292., 286., 5.), FVector(292., 286., 5.), FVector(292., 2., 5.), FVector(-292., 2., 5.), FVector2f(0.f, 0.f), FVector2f(1.f, 1.f), FPalmModel::Solid);
        Into->Pane = FPalmCast::Of(Pane);
        Into->Took = FPlatformTime::Seconds() - From;
    });
    return true;
}

UMaterialInstanceDynamic* UPalmShopFronts::Paint(int32 Slot, UMaterialInterface* Of)
{
    UMaterialInstanceDynamic* const Made = UMaterialInstanceDynamic::Create(Of ? Of : Base[Slot == FPalmModel::Solid ? 0 : 1].Get(), this);
    UTexture* const Picture = Cast<UTexture>(Kept[0]);
    if (!Made || !Picture) return Made;
    Made->SetTextureParameterValue(TEXT("Albedo"), Picture);
    Made->SetTextureParameterValue(TEXT("EmissiveMap"), Picture);
    Made->SetVectorParameterValue(TEXT("Tint"), FLinearColor::White);
    Made->SetVectorParameterValue(TEXT("Glow"), FLinearColor::Black);
    Made->SetVectorParameterValue(TEXT("UVScale"), FLinearColor(1.f, 1.f, 0.f, 0.f));
    Made->SetVectorParameterValue(TEXT("UVOffset"), FLinearColor(0.f, 0.f, 0.f, 0.f));
    Made->SetScalarParameterValue(TEXT("Roughness"), .62f);
    Made->SetScalarParameterValue(TEXT("Metallic"), 0.f);
    Made->SetScalarParameterValue(TEXT("Opacity"), 1.f);
    Made->SetScalarParameterValue(TEXT("UseSurfaceMask"), 0.f);
    return Made;
}

void UPalmShopFronts::Light()
{
    // Goods shine as if the lamps of the shop were on them, which are painted in; the lamps themselves and the neon are what one sees from afar.
    // Beside the sunny street a window is no lamp. And who shuts his shop leaves a light on, or half the street were black holes.
    const FLinearColor Tints[Lamps] = {{1.f, .84f, .62f}, {.90f, .98f, 1.f}, {.86f, .74f, 1.f}};
    const float Night = NightOf(GetWorld()), Full = FMath::Lerp(.5f, 1.f, Night) * Glow, Low = FMath::Lerp(.5f, 1.f, Night) * FMath::Min(Glow, 1.f) * (bFine ? FMath::Lerp(1.f, 1.7f, Night) : 1.f);
    for (int32 I = 0; I < Inside.Num(); ++I)
    {
        const int32 Slot = I % FPalmModel::Slots, Of = I / FPalmModel::Slots;
        if (Inside[I]) Inside[I]->SetVectorParameterValue(TEXT("Glow"), Slot == FPalmModel::Lamp ? FLinearColor::White * (Of % 2 ? 3.6f * Full : .25f * Low) : Tints[Of / 2] * (Of % 2 ? 1.15f * Full : .15f * Low));
    }
    for (int32 I = 0; I < Rooms.Num(); ++I) if (Rooms[I]) Rooms[I]->SetScalarParameterValue(TEXT("Brightness"), I % 2 ? 1.35f * Full : .17f * Low);
    if (Street.IsValidIndex(FPalmModel::Slots) && Street[FPalmModel::Slots]) Street[FPalmModel::Slots]->SetVectorParameterValue(TEXT("Glow"), FLinearColor::White * .06f);
    // The bulbs and tubes of the fronts by night; by day one just sees that they are on.
    if (Street.IsValidIndex(FPalmModel::Lamp) && Street[FPalmModel::Lamp]) Street[FPalmModel::Lamp]->SetVectorParameterValue(TEXT("Glow"), FLinearColor::White * FMath::Lerp(.35f, 3.2f, Night) * Glow);
    Shown = -1.f;       // what they throw on the pavement comes after, see Throw
}

bool UPalmShopFronts::Dye()
{
    if (Kept.Num() == 0)
    {
        UTexture2D* const Picture = Stock->Picture.Num() ? FPalmPaper::Texture(FIntPoint(PalmShopArt::Side, PalmShopArt::Side), Stock->Picture, true) : nullptr;
        if (!Picture) { bFailed = true; return true; }
        Kept.Add(Picture);
        Stock->Picture.Empty();
        PalmCity::Did(TEXT("shop picture"));
        return false;
    }
    if (Inside.Num() == 0)
    {
        for (int32 I = 0; I < Lamps * 2 * FPalmModel::Slots; ++I) Inside.Add(Paint(I % FPalmModel::Slots));
        for (int32 S = 0; S <= FPalmModel::Slots; ++S) Street.Add(Paint(FMath::Min<int32>(S, FPalmModel::Lamp)));
        Rooms.SetNum(PalmShopArt::Trades * 2);
        Windows.SetNum(PalmShopArt::Trades * 2);
        Shells.SetNum(Shops.Num());
        Pane = Stock->Pane.Mesh(this, {Base[2].Get()});
        if (bFine) AsFront(Pane);
        if (Base[3]) Cloth = Paint(FPalmModel::Solid, Base[3]);
        for (int32 Q = 0; Q < PalmShopShapes::Quarters * PalmShopShapes::Coats; ++Q)
        {
            Hems.Add(Stock->Hems[Q].Mesh(this, {Cloth ? Cloth.Get() : Street[0].Get()}));
            Hangs.Add(Stock->Hangs[Q]);
        }
        Pole = Stock->Pole.Mesh(this, {nullptr, nullptr, Inside[Cold * 2 * FPalmModel::Slots + FPalmModel::Slots].Get()});
        return false;
    }
    while (Next < PalmShopArt::Trades && Stock->Rooms[Next][0].Num() == 0) ++Next;
    if (Next >= PalmShopArt::Trades)
    {
        Glow = FMath::Clamp(CVarShopGlow.GetValueOnGameThread(), 0.f, 4.f);
        Light();
        return true;
    }
    UTextureCube* const Room = RoomTexture(Stock->Rooms[Next]);
    Kept.Add(Room);
    for (int32 Open = 0; Open < 2 && Room; ++Open)
    {
        UMaterialInstanceDynamic* const Made = UMaterialInstanceDynamic::Create(Base[2], this);
        if (!Made) continue;
        // It picks one of four by the place; here all four are the same.
        for (const TCHAR* const Name : {TEXT("Interior TexCube"), TEXT("Param"), TEXT("Param_1"), TEXT("Param_2")}) Made->SetTextureParameterValue(Name, Room);
        Made->SetScalarParameterValue(TEXT("Tiling"), 1.f);
        Rooms[Next * 2 + Open] = Made;
    }
    PalmCity::Did(TEXT("shop room"));
    ++Next;
    return false;
}

UStaticMeshComponent* UPalmShopFronts::Put(UStaticMesh* Mesh, const FTransform& At, float Far, bool bFront)
{
    if (!Mesh || !IsValid(Holder)) return nullptr;
    UStaticMeshComponent* const Part = NewObject<UStaticMeshComponent>(Holder, NAME_None, RF_Transient);
    Holder->AddInstanceComponent(Part);
    Part->SetMobility(EComponentMobility::Movable);
    Part->SetStaticMesh(Mesh);
    // Bodies, bullets and the camera stop at the front, or one stood in the window. The walls of these houses stop nothing.
    if (bFront) Part->SetCollisionProfileName(TEXT("BlockAll")); else Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Part->SetGenerateOverlapEvents(false);
    Part->SetCanEverAffectNavigation(false);
    Part->SetCastShadow(bFront);
    Part->SetReceivesDecals(false);
    Part->SetVisibleInRayTracing(false);
    Part->bAffectDistanceFieldLighting = false;
    Part->bAffectDynamicIndirectLighting = false;
    Part->SetupAttachment(Holder->GetRootComponent());
    Part->SetRelativeTransform(At);
    Part->SetCullDistance(Far);
    Part->RegisterComponent();
    return Part;
}

void UPalmShopFronts::Cast(FShopAt& Shop)
{
    const int32 I = int32(&Shop - Shops.GetData()), Kind = Shop.Is.Trade * 2 + (Shop.Is.bDoorLeft ? 1 : 0);
    const FPalmCast& Front = Stock->Fronts[I];
    Shells[I] = Front.Mesh(this, {Street[0].Get(), Street[1].Get(), Street[2].Get()}, Stock->Bodies[I]);
    Tris += Front.Tris;
    PalmCity::Did(TEXT("shop front"));
    if (Shop.Is.bShut || Windows[Kind]) return;
    Windows[Kind] = Stock->Goods[Kind].Mesh(this, {});
    if (bFine) AsFront(Windows[Kind]);
    Tris += Stock->Goods[Kind].Tris;
}

void UPalmShopFronts::Build(FShopAt& Shop)
{
    const int32 I = int32(&Shop - Shops.GetData());
    Shop.Front = Put(Shells[I], Shop.At, 26000.f, true);
    // The paint has to know where the cloth is held, and which way the wind may push it.
    if (const int32 Q = HemOf(Shop.Is); Hems.IsValidIndex(Q))
        if (UStaticMeshComponent* const Hem = Put(Hems[Q], Shop.At, 16000.f, false))
        {
            const FVector Out = Shop.At.GetUnitAxis(EAxis::X);
            Hem->SetCustomPrimitiveDataVector4(0, FVector4(Shop.At.GetLocation().Z + Hangs[Q].X, Hangs[Q].Y, Out.X, Out.Y));
        }
    if (!Shop.Is.bShut)
    {
        Shop.Goods = Put(Windows[Shop.Is.Trade * 2 + (Shop.Is.bDoorLeft ? 1 : 0)], Shop.At, 11000.f, false);
        Shop.Room = Put(Pane, Shop.At, 26000.f, false);
        if (Shop.Is.Trade == 9) Shop.Pole = Put(Pole, FTransform(Shop.At.GetRotation(), Shop.At.TransformPosition(FVector(104., Shop.Is.bDoorLeft ? 97. : -97., 128.))), 6000.f, false);
    }
    Dress(Shop, !Shop.Is.bShut && IsOpen(Shop.Is.Trade, Shop.bEarly, PalmCity::Now(GetWorld()).Hour));
    PalmCity::Did(TEXT("shop front"));
}

void UPalmShopFronts::Dress(FShopAt& Shop, bool bOpen)
{
    Shop.Open = bOpen ? 1 : 0;
    if (UStaticMeshComponent* const Part = Shop.Goods.Get())
    {
        const int32 First = (LampOf(Shop.Is.Trade) * 2 + (bOpen ? 1 : 0)) * FPalmModel::Slots;
        for (int32 S = 0; S < FPalmModel::Slots; ++S) Part->SetMaterialByName(FName(*FString::Printf(TEXT("S%d"), S)), Inside[First + S]);
    }
    if (UStaticMeshComponent* const Part = Shop.Room.Get()) if (UMaterialInterface* const Room = Rooms[Shop.Is.Trade * 2 + (bOpen ? 1 : 0)]) Part->SetMaterial(0, Room);
    if (UStaticMeshComponent* const Part = Shop.Front.Get()) Part->SetMaterialByName(TEXT("S2"), Street[bOpen ? int32(FPalmModel::Lamp) : int32(FPalmModel::Slots)]);
    if (UStaticMeshComponent* const Part = Shop.Pole.Get()) Part->SetMaterial(0, Inside[(Cold * 2 + (bOpen ? 1 : 0)) * FPalmModel::Slots]);
}

void UPalmShopFronts::Hours()
{
    if (Shops.Num() == 0) return;
    Turn = (Turn + 1) % Shops.Num();
    FShopAt& Shop = Shops[Turn];
    const float Hour = PalmCity::Now(GetWorld()).Hour;
    const bool bOpen = !Shop.Is.bShut && IsOpen(Shop.Is.Trade, Shop.bEarly, Hour);
    if (bOpen != (Shop.Open == 1)) { Dress(Shop, bOpen); ++Changed; }
    if (Turn != 0 || Changed == 0) return;
    int32 Open = 0;
    for (const FShopAt& Each : Shops) Open += Each.Open == 1 ? 1 : 0;
    UE_LOG(LogTemp, Display, TEXT("PALM_SHOPFRONTS hour=%.1f open=%d of=%d changed=%d"), Hour, Open, Shops.Num(), Changed);
    Changed = 0;
}

void UPalmShopFronts::Throw(float DeltaSeconds, const FVector& Eye, const FVector& Ahead)
{
    const UWorld* const World = GetWorld();
    const float Dark = NightOf(World);
    const double Now = World->GetTimeSeconds();
    // Where the frames come late half of them do, until it is well again.
    bFew = PalmCity::Now(World).Late > (bFew ? .08f : .2f);
    const int32 Real = FMath::Clamp(CVarShopLights.GetValueOnGameThread(), 0, 4) / (bFew ? 2 : 1), Cards = FMath::Clamp(CVarShopPools.GetValueOnGameThread(), 0, bFine ? 12 : 5) / (bFew ? 2 : 1);
    if (Now >= ChooseAt)
    {
        ChooseAt = Now + .3;
        Best.Reset();
        Close = 0;
        const FVector Near = Eye + Ahead * 900.;
        const APlayerController* const PC = World->GetFirstPlayerController();
        const double Wide = PC && PC->PlayerCameraManager ? FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(PC->PlayerCameraManager->GetFOVAngle(), 10.f, 140.f) * .5)) : 1.;
        bool bSeen = false;
        for (int32 Many = Dark > 0.f ? Real + Cards : 0; Many > 0;)
        {
            // The lamps are for who walks there. A card is for who looks down the street: through a long lens none of the nearest is in the picture.
            bSeen |= bFine && Best.Num() > Real;
            int32 First = INDEX_NONE;
            double Off = FMath::Square(bSeen ? 11000. : 5500.);
            for (int32 I = 0; I < Shops.Num(); ++I)
            {
                if (Shops[I].Open != 1 || Best.Contains(I)) continue;
                double D = FVector::DistSquared2D(Shops[I].At.GetLocation(), bSeen ? Eye : Near);
                if (bSeen)
                {
                    const FVector Way = Shops[I].At.GetLocation() - Eye;
                    if (const double Along = Way.X * Ahead.X + Way.Y * Ahead.Y; Along < 0. || FMath::Abs(Way.X * Ahead.Y - Way.Y * Ahead.X) > Along * Wide + 500.) D *= 9.;
                }
                // One that is lit stays so until another is a good deal nearer.
                if (!Throws.ContainsByPredicate([I](const FThrow& T) { return T.Shop == I; })) D *= 1.35;
                if (D < Off) { Off = D; First = I; }
            }
            if (First == INDEX_NONE)
            {
                // Late at night, or from afar, there may be nobody open near by. Those he sees shine all the same.
                if (bSeen || !bFine) break;
                bSeen = true;
                continue;
            }
            Best.Add(First);
            Close += bSeen ? 0 : 1;
            --Many;
        }
    }
    const int32 ForLamps = FMath::Min(Real, Close);
    const FLinearColor Tints[Lamps] = {{1.f, .72f, .42f}, {.80f, .92f, 1.f}, {.80f, .45f, 1.f}};
    // Where one walks up to a shop its card goes out while the lamp comes on: for that there is one card more.
    const int32 Spare = Cards > 0 ? Cards + 1 : 0;
    int32 Made = 0;
    for (const FThrow& Each : Throws) Made += Each.bLamp ? 1 : 0;
    const bool bLampNext = Made < ForLamps;
    if (IsValid(Holder) && (bLampNext || (Best.Num() > ForLamps && Throws.Num() - Made < Spare)))
    {
        // One a frame.
        FThrow& New = Throws.AddDefaulted_GetRef();
        New.bLamp = bLampNext;
        if (bLampNext)
        {
            USpotLightComponent* const Lamp = NewObject<USpotLightComponent>(Holder, NAME_None, RF_Transient);
            Holder->AddInstanceComponent(Lamp);
            Lamp->SetMobility(EComponentMobility::Movable);
            Lamp->SetupAttachment(Holder->GetRootComponent());
            Lamp->SetIntensityUnits(ELightUnits::Candelas);
            Lamp->SetIntensity(0.f);
            Lamp->SetAttenuationRadius(780.f);
            Lamp->SetInnerConeAngle(38.f);
            Lamp->SetOuterConeAngle(74.f);
            Lamp->SetSourceRadius(40.f);
            Lamp->SetSpecularScale(bFine ? FMath::Lerp(.35f, 1.f, WetShown) : .35f);
            Lamp->SetCastShadows(false);
            Lamp->MaxDrawDistance = 7000.f;
            Lamp->MaxDistanceFadeRange = 1500.f;
            Lamp->SetVisibility(false);
            Lamp->RegisterComponent();
            New.Lamp = Lamp;
        }
        else
        {
            UStaticMesh* const Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
            UMaterialInterface* const Shine = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/BlastFx/Materials/M_PalmGlow.M_PalmGlow"));
            UStaticMeshComponent* const Card = Plane && Shine ? Put(Plane, FTransform::Identity, bFine ? 12000.f : 7000.f, false) : nullptr;
            UMaterialInstanceDynamic* const Dyed = Card ? UMaterialInstanceDynamic::Create(Shine, this) : nullptr;
            if (Dyed) { Kept.Add(Dyed); Card->SetMaterial(0, Dyed); Card->SetVisibility(false); New.Card = Card; New.Paint = Dyed; }
        }
    }
    // A lamp keeps its shop while it is among the next, too, or they would jump to and fro; but the very nearest is not to wait for that. One of them leaves at a time.
    bool bBare = Real > 1 && Close > 0;
    for (const FThrow& Each : Throws) if (bBare && Each.bLamp && (!Each.bStays || Each.Shop == Best[0])) bBare = false;
    // The lamps first. A card shines where there is none, and goes when one has come.
    for (const bool bLamp : {true, false})
    {
        int32 Nth = 0;
        for (FThrow& Each : Throws)
        {
            if (Each.bLamp != bLamp) continue;
            const bool bMay = Nth++ < (bLamp ? Real : Spare);
            USpotLightComponent* const Lamp = Each.Lamp.Get();
            UStaticMeshComponent* const Card = Each.Card.Get();
            if (!Lamp && !Card) continue;
            const auto Taken = [this, &Each, bLamp](int32 Shop)
            {
                return Throws.ContainsByPredicate([&Each, bLamp, Shop](const FThrow& T) { return &T != &Each && T.Shop == Shop && (T.bLamp == bLamp || (T.bLamp && T.bStays)); });
            };
            const int32 Rank = Each.Shop == INDEX_NONE ? INDEX_NONE : Best.Find(Each.Shop);
            Each.bStays = bMay && Rank != INDEX_NONE && (bLamp ? Rank < FMath::Min(Close, ForLamps + (Each.bStays && !bBare ? 1 : 0)) : !Taken(Each.Shop));
            if (!Each.bStays && Each.Level <= 0.f)
            {
                Each.Shop = INDEX_NONE;
                // The lamps are for the very nearest.
                for (int32 B = 0; bMay && B < (bLamp ? ForLamps : Best.Num()); ++B) if (!Taken(Best[B])) { Each.Shop = Best[B]; break; }
                if (Each.Shop == INDEX_NONE) continue;
                Each.bStays = true;
                const FShopAt& Shop = Shops[Each.Shop];
                const double Side = Shop.Is.bDoorLeft ? 1. : -1.;
                const FLinearColor Tint = Tints[LampOf(Shop.Is.Trade)];
                if (Lamp)
                {
                    Lamp->SetWorldLocationAndRotation(Shop.At.TransformPosition(FVector(92., Side * -40., 262.)), FRotator(-52., Shop.At.Rotator().Yaw, 0.));
                    Lamp->SetLightColor(Tint);
                    Lamp->SetVisibility(true);
                }
                else
                {
                    Card->SetWorldTransform(FTransform(Shop.At.GetRotation(), Shop.At.TransformPosition(FVector(210., Side * -60., 4.)), FVector(4.6, 6., 1.)));
                    if (UMaterialInstanceDynamic* const Dyed = Each.Paint.Get()) Dyed->SetVectorParameterValue(TEXT("Tint"), Tint * 8.f);
                    Card->SetVisibility(true);
                }
                Each.Level = .01f;
                continue;
            }
            const float Was = Each.Level;
            Each.Level = FMath::Clamp(Each.Level + (Each.bStays && Shops[Each.Shop].Open == 1 ? 1.f : -1.f) * DeltaSeconds / .6f, 0.f, 1.f);
            if (Each.Level == Was && FMath::Abs(Dark - Shown) < .01f) continue;
            // Wet slabs throw back more of it.
            if (Lamp) { Lamp->SetIntensity(34.f * Each.Level * Dark * Glow); if (bFine) Lamp->SetSpecularScale(FMath::Lerp(.35f, 1.f, WetShown)); }
            else if (UMaterialInstanceDynamic* const Dyed = Each.Paint.Get()) Dyed->SetScalarParameterValue(TEXT("Glow"), (bFine ? FMath::Lerp(.14f, .24f, WetShown) : .11f) * Each.Level * Dark * Glow / 8.f);
            if (Each.Level > 0.f) continue;
            if (Lamp) Lamp->SetVisibility(false); else Card->SetVisibility(false);
            Each.Shop = INDEX_NONE;
            Each.bStays = false;
        }
    }
    if (FMath::Abs(Dark - Shown) < .01f) return;
    Light();
    Shown = Dark;
}

bool UPalmShopFronts::Raise()
{
    switch (Stage)
    {
    case EStage::Waits:
        if (!Start()) return true;
        Stage = EStage::Paints;
        return true;
    case EStage::Paints:
        if (!Work.IsCompleted()) return true;
        Next = 0;
        Stage = EStage::Dyes;
        break;
    case EStage::Dyes:
        if (!Dye()) break;
        if (bFailed) return true;
        Next = 0;
        Stage = EStage::Casts;
        break;
    case EStage::Casts:
        if (Next < Order.Num()) { Cast(Shops[Order[Next++]]); break; }
        Took = Stock->Took;
        // Thousands of small lists: the background throws them away.
        UE::Tasks::Launch(UE_SOURCE_LOCATION, [Old = MoveTemp(Stock)]() {});
        Stock.Reset();
        Next = 0;
        Stage = EStage::Builds;
        break;
    case EStage::Builds:
    {
        const UPalmWestEnd* const West = GetWorld()->GetSubsystem<UPalmWestEnd>();
        if (!West || !West->IsGrounded() || West->Sites().Num() != Shops.Num()) return true;
        if (Next < Order.Num())
        {
            FShopAt& Shop = Shops[Order[Next]];
            Shop.At = West->Sites()[Order[Next++]].At;
            Build(Shop);
            break;
        }
        int32 Kinds[PalmShopShapes::Quarters] = {}, Shut = 0, Bare = 0;
        for (const FShopAt& Shop : Shops) { ++Kinds[Shop.Is.Quarter % PalmShopShapes::Quarters]; Shut += Shop.Is.bShut ? 1 : 0; Bare += Shop.Gap > 0.f ? 1 : 0; }
        UE_LOG(LogTemp, Display, TEXT("PALM_SHOPFRONTS done shops=%d shut=%d gaps=%d quarters=%d/%d/%d/%d/%d/%d tris=%d hems=%d paint_ms=%.0f build_ms=%.0f"), Shops.Num(), Shut, Bare,
            Kinds[0], Kinds[1], Kinds[2], Kinds[3], Kinds[4], Kinds[5], Tris, Cloth ? 1 : 0, Took * 1000., Seconds * 1000.);
        if (PalmMap::Of(GetWorld()).bBeachMaps && Street.Num() >= FPalmModel::Slots)
            Counter = FPalmArmory::Raise(*Holder, {Street[0].Get(), Street[1].Get(), Street[2].Get()});
        Stage = EStage::Stands;
        break;
    }
    default:
        break;
    }
    return Stage == EStage::Stands;
}

void UPalmShopFronts::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UWorld* const World = GetWorld();
    if (!World || !PalmMap::Of(World).bLanes) return;
    const UPalmWestEnd* const West = World->GetSubsystem<UPalmWestEnd>();
    // It is taken away with the street it belongs to, or when that is put up anew.
    if (Stage != EStage::Waits && (!IsWanted() || !IsValid(Holder) || !West || West->Raised() != Seen || West->Sites().Num() == 0 || bFine != (CVarShopFine.GetValueOnGameThread() != 0))) { Clear(); Seen = 0; return; }
    if (!IsWanted() || !Black.Look(World)) return;
    if (Stage != EStage::Stands)
    {
        const double From = FPlatformTime::Seconds();
        Black.Build([this]() { return Raise(); });
        Seconds += FPlatformTime::Seconds() - From;
        return;
    }
    const APlayerController* const PC = World->GetFirstPlayerController();
    if (Black.bNow || World->IsPaused() || !PC || !PC->PlayerCameraManager) return;
    if (const float Want = FMath::Clamp(CVarShopGlow.GetValueOnGameThread(), 0.f, 4.f); Want != Glow) { Glow = Want; Light(); }
    if (Counter) Counter->Tick(World->GetTimeSeconds());
    Hours();
    if (const float Wet = bFine ? FMath::Clamp(PalmCity::Now(World).Wet, 0.f, 1.f) : 0.f; FMath::Abs(Wet - WetShown) > .04f || (Wet <= 0.f && WetShown > 0.f))
    {
        WetShown = Wet;
        for (const int32 Slot : {int32(FPalmModel::Solid), int32(FPalmModel::Cut)}) if (Street.IsValidIndex(Slot)) UPalmFrontage::Soak(Street[Slot], Wet);
        UPalmFrontage::Soak(Cloth, Wet);
        Shown = -1.f;
    }
    if (const float Pull = UPalmFrontage::Gust(World); Cloth && FMath::Abs(Pull - GustShown) > .02f)
    {
        GustShown = Pull;
        Cloth->SetScalarParameterValue(TEXT("Gust"), Pull);
    }
    const FVector Eye = PC->PlayerCameraManager->GetCameraLocation(), Ahead = PC->PlayerCameraManager->GetCameraRotation().Vector().GetSafeNormal2D();
    Throw(DeltaSeconds, Eye, Ahead);
    Spin = FMath::Fmod(Spin + DeltaSeconds * 95.f, 360.f);
    for (FShopAt& Shop : Shops)
        if (UStaticMeshComponent* const Part = Shop.Open == 1 ? Shop.Pole.Get() : nullptr)
            if (FVector::DistSquared2D(Part->GetComponentLocation(), Eye) < FMath::Square(5000.)) Part->SetRelativeRotation(FRotator(0., Shop.At.Rotator().Yaw + Spin, 0.));
}
