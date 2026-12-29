#include "PalmShopDepth.h"
#include "PalmShopPrints.inl"

#include "PalmCityState.h"
#include "PalmFrontage.h"
#include "PalmMap.h"
#include "PalmModel.h"
#include "PalmPicture.h"
#include "Async/Async.h"
#include "CollisionQueryParams.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Level.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "ImageUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/Crc.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/MemoryReader.h"
#include "StaticMeshAttributes.h"

namespace
{
TAutoConsoleVariable<int32> CVarDepth(TEXT("palm.ShopDepth"), 1, TEXT("1 = the halls behind the shop windows of the promenade are furnished, and their doors have frames, plates and handles. 0 = as the map has them."));
TAutoConsoleVariable<int32> CVarDepthKinds(TEXT("palm.ShopDepth.Kinds"), 1, TEXT("1 = seven kinds of shops, no two neighbours alike, and walls between those that share a hall. 0 = as it was: cafes, surf shops and gift shops in turn."));
TAutoConsoleVariable<int32> CVarDepthStock(TEXT("palm.ShopDepth.Stock"), 1, TEXT("1 = goods in those shops stand in groups with gaps, two arrangements in turns, cards, hours and names are in Chinese and English, and the floor is darker where things stand on it. 0 = as it was."));
TAutoConsoleVariable<float> CVarDepthGlow(TEXT("palm.ShopDepth.Glow"), 1.f, TEXT("How warm and bright it is in those shops, times what the hour says."));

namespace Shop = PalmShopPlan;

// The stretch of the avenue that has houses on its landward side, how far the pavement is from there, and how deep into the houses it is worth looking.
constexpr double DepthFrom = 2500., DepthTo = 38500., DepthPavement = -985., DepthFront = 1500., DepthDeepest = 4300.;
constexpr int32 DepthSide = 2048, DepthMaps = 1024;
constexpr float DepthNear = 5200.f, DepthFar = 6500.f, DepthShadeFar = 5200.f;      // in centimetres: where small things go, where all is gone, and where the dark on the floor goes

bool ShinesShop(int32 Shape) { return Shape == Shop::BackGlow || Shape == Shop::CaseGlow || Shape == Shop::PendantGlow; }
bool ShinesDay(int32 Shape) { return Shape == Shop::Strip || Shape == Shop::BarberGlow || Shape == Shop::PoleGlow; }
bool TubeShop(int32 Shape) { return Shape == Shop::Neon || Shape == Shop::Groove; }
bool FloorShop(int32 Shape) { return Shape == Shop::FloorChecker || Shape == Shop::FloorOak || (Shape >= Shop::FloorDark && Shape <= Shop::FloorChess); }
// What is large enough to be missed when it throws no shadow.
bool ShadowShop(int32 Shape)
{
    return Shape == Shop::Counter || Shape == Shop::Table || Shape == Shop::Chair || Shape == Shop::Stool || Shape == Shop::Planter || Shape == Shop::Bench || (Shape >= Shop::DeckCafe && Shape <= Shop::DeckGift)
        || (Shape >= Shop::Boards && Shape <= Shop::Shelves) || Shape == Shop::RecordBin || Shape == Shop::FlowerStand || Shape == Shop::BarberChair || (Shape >= Shop::DeckRecords && Shape <= Shop::DeckBarber);
}
// What stands on the ground and may not stand in something of the map.
bool StandsShop(int32 Shape) { return Shape == Shop::BackBarA || Shape == Shop::BackBarB || Shape == Shop::FlowerShelf || Shape == Shop::BreadRack || Shape == Shop::BarberStation || ShadowShop(Shape); }

// What lies on one of those, or shines in it.
bool RestsShop(int32 Shape) { return Shape == Shop::BackGlow || (Shape >= Shop::Espresso && Shape <= Shop::Till) || Shape == Shop::BarberGlow || Shape == Shop::PoleGlow; }

// Restock.phs has two of each of these, one after the other; they take turns with one another along a wall. See AGAIN in Tools/ShopDepth/kit.py.
constexpr int32 DepthAgain[] = {Shop::TeeWall, Shop::Shelves, Shop::CoverWall, Shop::RecordBin, Shop::BreadRack};
constexpr int32 DepthAgainMany = UE_ARRAY_COUNT(DepthAgain);
/** The shape that a cast is one of; the second ones come after all others. */
int32 DepthShape(int32 Cast) { return Cast < Shop::Shapes ? Cast : DepthAgain[Cast - Shop::Shapes]; }

#include "PalmRecordBins.inl"

// Cards, hours and names in two languages, laid over the picture before its smaller sizes are made: x and y there, how wide and how high, x and y on Shop_zh.jpg. ZH in Tools/ShopDepth/atlas.py.
constexpr int32 DepthWords[][6] = {{512, 512, 256, 256, 0, 0}, {1792, 768, 256, 128, 0, 256}, {1536, 768, 256, 384, 256, 0}, {0, 1536, 512, 256, 512, 0}, {512, 1536, 512, 256, 512, 256}, {1024, 1536, 512, 256, 512, 512},
    {768, 1152, 512, 256, 0, 384}, {1280, 1152, 512, 256, 0, 640}, {1536, 1536, 512, 256, 512, 768}, {1536, 1792, 512, 256, 0, 896}, {0, 768, 512, 96, 512, 1024}, {1024, 768, 512, 96, 512, 1120}};
#include "PalmShopFeet.inl"
constexpr int32 DepthWordsWide = 1024, DepthWordsHigh = 1216;

bool LayDepthWords(TArray<FColor>& Dots, int32 Wide)
{
    FImage Image;
    if (Wide != DepthSide || !FImageUtils::LoadImage(*(FPaths::ProjectDir() / TEXT("Resources/PalmDetail/ShopDepth/Shop_zh.jpg")), Image) || Image.SizeX != DepthWordsWide || Image.SizeY != DepthWordsHigh || Image.NumSlices != 1) return false;
    if (Image.Format != ERawImageFormat::BGRA8) Image.ChangeFormat(ERawImageFormat::BGRA8, Image.GammaSpace);
    const FColor* const From = Image.AsBGRA8().GetData();
    for (const auto& W : DepthWords)
        for (int32 Y = 0; Y < W[3]; ++Y) FMemory::Memcpy(&Dots[(W[1] + Y) * Wide + W[0]], From + (W[5] + Y) * DepthWordsWide + W[4], W[2] * sizeof(FColor));
    return true;
}

// The dark round the foot of a thing: full inside, none outside, half of it where the thing ends, so that two that stand side by side make one.
constexpr double DepthShadeEdge = .16, DepthShadeUp = 1.6;            // of its size to either side; and how high it lies, above the boards of the floor
void PaintDepthShade(PalmPicture::FSizes& Out)
{
    constexpr int32 Wide = 64;
    TArray<FColor> Dots;
    Dots.SetNumUninitialized(Wide * Wide);
    const auto In = [](int32 I) { const float T = (I + .5f) / Wide; return FMath::SmoothStep(0.f, float(2. * DepthShadeEdge / (1. + 2. * DepthShadeEdge)), FMath::Min(T, 1.f - T)); };
    for (int32 Y = 0; Y < Wide; ++Y)
        for (int32 X = 0; X < Wide; ++X) { const float Is = 1.f - .46f * In(X) * In(Y); Dots[Y * Wide + X] = FLinearColor(Is, Is, Is).ToFColor(true); }
    PalmPicture::Shrink(MoveTemp(Dots), Wide, Wide, PalmPicture::EUse::Colour, Out);
}

bool OpenShop(const TCHAR* File, int32 Wide, PalmPicture::EUse Use, bool bMask, PalmPicture::FSizes& Out, bool* bWords = nullptr)
{
    FImage Image;
    if (!FImageUtils::LoadImage(*(FPaths::ProjectDir() / TEXT("Resources/PalmDetail/ShopDepth") / File), Image) || Image.SizeX != Wide || Image.SizeY != Wide || Image.NumSlices != 1) return false;
    if (Image.Format != ERawImageFormat::BGRA8) Image.ChangeFormat(ERawImageFormat::BGRA8, Image.GammaSpace);
    TArray<FColor> Dots;
    Dots.Append(Image.AsBGRA8().GetData(), Wide * Wide);
    // Occlusion, roughness, metal becomes what the city's paint reads: metal, occlusion, nothing, gloss.
    if (bMask) for (FColor& C : Dots) C = FColor(C.B, C.R, 0, 255 - C.G);
    if (bWords) *bWords = LayDepthWords(Dots, Wide);
    if (Use == PalmPicture::EUse::Colour && Wide == DepthSide)
    {
        // The sixteen label cells are immediately left of the price cards.
        // Do not overwrite the alternate language, shop signs or wear maps.
        PalmShopPrints::FSheet Sheet;
        int32 Count = 0;
        if (Sheet.Open())
            for (int32 I = 0; I < 16; ++I)
            {
                const int32 X = 256 + (I % 4) * 64, Y = 512 + (I / 4) * 64;
                if (Sheet.Label(Dots, Wide, FIntRect(X, Y, X + 64, Y + 64), I)) ++Count;
            }
        UE_LOG(LogTemp, Display, TEXT("PALM_SHOP_PRINT coast=%d"), Count);
    }
    PalmPicture::Shrink(MoveTemp(Dots), Wide, Wide, Use, Out);
    return Out.Mips.Num() > 0;
}

// A bundle: whole numbers for everything but the places, see Tools/ShopDepth/kit.py.
bool ReadShop(const TCHAR* File, uint32 Shapes, TArray<FPalmCast>& Into, TArray<FBox>& Sizes)
{
    TArray<uint8> Bytes;
    if (!FFileHelper::LoadFileToArray(Bytes, *(FPaths::ProjectDir() / TEXT("Resources/PalmDetail/ShopDepth") / File), FILEREAD_Silent) || Bytes.Num() < 12) return false;
    FMemoryReader In(Bytes);
    uint32 Magic = 0, Sum = 0, Many = 0;
    In << Magic << Sum << Many;
    if (Magic != 0x31534850u || Sum != FCrc::MemCrc32(Bytes.GetData() + 8, Bytes.Num() - 8) || Many != Shapes) return false;
    for (uint32 K = 0; K < Many; ++K)
    {
        uint32 Points = 0, Corners = 0;
        In << Points << Corners;
        if (!Points || Points > 65535 || !Corners || Corners > 90000 || Corners % 3 || In.Tell() + int64(Points) * 30 + int64(Corners) * 2 > Bytes.Num()) return false;
        TArray<FVector3f> At;
        TArray<int16> Frame;
        TArray<uint16> Uv, Index;
        At.SetNumUninitialized(Points); Frame.SetNumUninitialized(Points * 7); Uv.SetNumUninitialized(Points * 2); Index.SetNumUninitialized(Corners);
        In.Serialize(At.GetData(), Points * 12);
        In.Serialize(Frame.GetData(), Points * 14);
        In.Serialize(Uv.GetData(), Points * 4);
        In.Serialize(Index.GetData(), Corners * 2);
        FPalmCast& Cast = Into.AddDefaulted_GetRef();
        FBox& Size = Sizes.Add_GetRef(FBox(ForceInit));
        FMeshDescription& Mesh = *(Cast.Shape = MakeShared<FMeshDescription>());
        FStaticMeshAttributes Has(Mesh);
        Has.Register();
        auto Uvs = Has.GetVertexInstanceUVs();
        Uvs.SetNumChannels(1);
        Mesh.ReserveNewVertices(Points); Mesh.ReserveNewVertexInstances(Points); Mesh.ReserveNewTriangles(Corners / 3);
        const FPolygonGroupID Group = Mesh.CreatePolygonGroup();
        Has.GetPolygonGroupMaterialSlotNames()[Group] = FName(TEXT("S0"));
        Cast.Slots.Add(0);
        auto Where = Has.GetVertexPositions();
        auto Normals = Has.GetVertexInstanceNormals();
        auto Tangents = Has.GetVertexInstanceTangents();
        auto Signs = Has.GetVertexInstanceBinormalSigns();
        auto Colours = Has.GetVertexInstanceColors();
        TArray<FVertexInstanceID> Of;
        Of.Reserve(Points);
        for (uint32 I = 0; I < Points; ++I)
        {
            if (At[I].ContainsNaN() || At[I].GetAbsMax() > 400.f) return false;
            Size += FVector(At[I]);
            const int16* const F = &Frame[I * 7];
            const FVertexID Id = Mesh.CreateVertex();
            Where[Id] = At[I];
            const FVertexInstanceID V = Mesh.CreateVertexInstance(Id);
            Of.Add(V);
            Normals[V] = FVector3f(F[0], F[1], F[2]).GetSafeNormal(UE_SMALL_NUMBER, FVector3f::UpVector);
            Tangents[V] = FVector3f(F[3], F[4], F[5]).GetSafeNormal(UE_SMALL_NUMBER, FVector3f::ForwardVector);
            Signs[V] = F[6] < 0 ? -1.f : 1.f;
            Uvs.Set(V, 0, FVector2f(Uv[I * 2], Uv[I * 2 + 1]) / 65535.f);
            Colours[V] = FVector4f(1.f, 1.f, 1.f, 1.f);
        }
        for (uint32 I = 0; I < Corners; I += 3)
        {
            const uint16 A = Index[I], B = Index[I + 1], C = Index[I + 2];
            if (A >= Points || B >= Points || C >= Points) return false;
            if (A == B || B == C || C == A) continue;
            const FVertexInstanceID Three[] = {Of[A], Of[B], Of[C]};
            Mesh.CreateTriangle(Group, MakeArrayView(Three));
            ++Cast.Tris;
        }
    }
    return !In.IsError();
}

UMaterialInstanceDynamic* PaintShop(UObject* Owner, UTexture2D* Colour, UTexture2D* Bumps, UTexture2D* Mask)
{
    UMaterialInterface* const Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/World/Materials/M_Palm_Solid.M_Palm_Solid"), nullptr, LOAD_NoWarn | LOAD_Quiet);
    UMaterialInstanceDynamic* const Made = Base && Colour ? UMaterialInstanceDynamic::Create(Base, Owner) : nullptr;
    if (!Made) return nullptr;
    Made->SetTextureParameterValue(TEXT("Albedo"), Colour);
    Made->SetTextureParameterValue(TEXT("EmissiveMap"), Colour);        // what shines does so in its own colour
    Made->SetVectorParameterValue(TEXT("Tint"), FLinearColor::White);
    Made->SetVectorParameterValue(TEXT("Glow"), FLinearColor::Black);
    Made->SetVectorParameterValue(TEXT("UVScale"), FLinearColor(1.f, 1.f, 0.f, 0.f));
    Made->SetVectorParameterValue(TEXT("UVOffset"), FLinearColor(0.f, 0.f, 0.f, 0.f));
    Made->SetScalarParameterValue(TEXT("Roughness"), .6f);
    Made->SetScalarParameterValue(TEXT("Metallic"), 0.f);
    Made->SetScalarParameterValue(TEXT("Opacity"), 1.f);
    Made->SetScalarParameterValue(TEXT("UseSurfaceMask"), Bumps && Mask ? 1.f : 0.f);
    if (Bumps) Made->SetTextureParameterValue(TEXT("Normals"), Bumps);
    if (Mask) Made->SetTextureParameterValue(TEXT("SurfaceMask"), Mask);
    return Made;
}

float NightShop(const UWorld* World) { return UPalmMapStage::DayRaised(World) ? 0.f : FMath::GetMappedRangeValueClamped(FVector2f(.15f, .6f), FVector2f(0.f, 1.f), PalmCity::Dark(World)); }
}

struct UPalmShopDepth::FStock
{
    TArray<FPalmCast> Casts;
    TArray<FBox> Sizes;
    PalmPicture::FSizes Colour, Bumps, Mask, Shade;
    FRecordPrint Records;
    bool bRead = false, bAgain = false, bWords = false;     // Casts: all shapes, then the second of each of DepthAgain
    TArray<TPair<FPalmModel, FVector>> Feet;                // the dark on the floor of each shop, and where that is
    // What the map has there.
    std::vector<Shop::FBlock> Walls, Flats, Glasses;
    std::vector<Shop::FPane> Panes;
    std::vector<Shop::FSeat> Chairs;
    TArray<FLeaf> Leaves;
};

void UPalmShopDepth::Deinitialize()
{
    Clear();
    Super::Deinitialize();
}

void UPalmShopDepth::Clear()
{
    if (Reading.IsValid()) Reading.Wait();
    Reading = {};
    if (IsValid(Holder)) Holder->Destroy();
    Holder = nullptr;
    Kept.Reset();
    Skin = Lamp = Tube = DaySkin = DayLamp = RoseSkin = Shade = nullptr;
    Stock.Reset();
    Places.Reset();
    Stage = EStage::Waits;
    LevelNow = Next = Waited = Skipped = Shops = Fronts = Bare = Doors = Shades = 0;
    for (int32& Each : ByKind) Each = 0;
    NightShown = MuchShown = -1.f;
    Seconds = 0.;
}

void UPalmShopDepth::See(const UStaticMeshComponent* Part, const FTransform& At)
{
    const FBox Own = Part->GetStaticMesh()->GetBoundingBox(), Is = Own.TransformBy(At);
    if (Is.Max.X < DepthPavement - DepthDeepest || Is.Min.X > DepthPavement + 900. || Is.Max.Y < DepthFrom - 2000. || Is.Min.Y > DepthTo + 2000. || Is.Min.Z > 900.) return;
    const FVector Size = Is.GetSize();
    const FString Name = Part->GetStaticMesh()->GetName();
    const Shop::FBlock Block{Is.Min.X, Is.Max.X, Is.Min.Y, Is.Max.Y, Is.Min.Z, Is.Max.Z};
    if (Name.Contains(TEXT("Glass")))
    {
        // A pane that looks at the avenue, of the ground floor.
        if (Size.X < 9. && Size.Y > 70. && Size.Z > 170. && Is.Min.Z < 190. && Is.Max.X < DepthPavement && Is.Max.X > DepthPavement - DepthFront && Is.Min.Y > DepthFrom && Is.Max.Y < DepthTo)
            Stock->Panes.push_back({(Is.Min.X + Is.Max.X) * .5, Is.Min.Y, Is.Max.Y, Is.Min.Z, Is.Max.Z});
        Stock->Glasses.push_back(Block);
        return;
    }
    const FVector Shape = Own.GetSize();
    if (Name.Contains(TEXT("Door")) && FMath::Min(Shape.X, Shape.Y) < 26. && FMath::Max(Shape.X, Shape.Y) > 75. && FMath::Max(Shape.X, Shape.Y) < 135. && Shape.Z > 190. && Shape.Z < 320.)
    {
        Stock->Leaves.Add({At, Own, Is});
        return;
    }
    if (Name.Contains(TEXT("Chair"))) { Stock->Chairs.push_back({Is.GetCenter().X, Is.GetCenter().Y}); return; }
    if (Size.Z < 14. && Size.X > 90. && Size.Y > 90.) Stock->Flats.push_back(Block);
    else if (Size.Z > 180. && FMath::Min(Size.X, Size.Y) < 45. && FMath::Max(Size.X, Size.Y) > 45.) Stock->Walls.push_back(Block);
}

bool UPalmShopDepth::Look()
{
    const TArray<ULevel*>& All = GetWorld()->GetLevels();
    TInlineComponentArray<UStaticMeshComponent*> Parts;
    for (int32 Left = 1500; Left > 0 && LevelNow < All.Num(); --Left)
    {
        const ULevel* const Level = All[LevelNow];
        if (!Level || Next >= Level->Actors.Num()) { ++LevelNow; Next = 0; continue; }
        const AActor* const Actor = Level->Actors[Next++];
        // What the program itself has put up is nothing of the map.
        if (!IsValid(Actor) || Actor->IsHidden() || Actor->GetClass() == AActor::StaticClass()) continue;
        Parts.Reset();
        Actor->GetComponents(Parts);
        for (const UStaticMeshComponent* const Part : Parts)
        {
            if (!Part || !Part->GetStaticMesh() || !Part->IsVisible()) continue;
            if (const UInstancedStaticMeshComponent* const Many = Cast<UInstancedStaticMeshComponent>(Part))
            {
                FTransform At;
                for (int32 I = 0; I < Many->GetInstanceCount(); ++I) if (Many->GetInstanceTransform(I, At, true)) See(Part, At);
            }
            else See(Part, Part->GetComponentTransform());
        }
    }
    return LevelNow >= All.Num();
}

bool UPalmShopDepth::Free(const FBox& Is) const
{
    TArray<FOverlapResult> Hits;
    GetWorld()->OverlapMultiByObjectType(Hits, Is.GetCenter(), FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeBox(Is.GetExtent()), FCollisionQueryParams(SCENE_QUERY_STAT(PalmShopDepth), false));
    // Only what one sees counts: not the boxes that keep people out of a hall.
    return !Hits.ContainsByPredicate([this](const FOverlapResult& Hit)
    {
        const UStaticMeshComponent* const Part = Cast<UStaticMeshComponent>(Hit.GetComponent());
        if (!Part || !Part->IsVisible() || !Part->GetStaticMesh() || Part->Bounds.BoxExtent.Z <= 8.) return false;
        // A corner of the house in one piece is a shell round the shop, and nothing that stands in it.
        return !(bSeven && Part->Bounds.BoxExtent.X > 125. && Part->Bounds.BoxExtent.Y > 125.);
    });
}

void UPalmShopDepth::Hang(const FLeaf& Leaf)
{
    // It turns about the origin of its shape, so the hand reaches for the other end. On either side of it: a handle as long as an arm, and a plate where feet and trolleys knock.
    const bool bAlongY = Leaf.Is.GetSize().Y > Leaf.Is.GetSize().X;
    const FVector Mid = Leaf.Is.GetCenter();
    const double A = bAlongY ? Leaf.Is.Min.Y : Leaf.Is.Min.X, B = bAlongY ? Leaf.Is.Max.Y : Leaf.Is.Max.X, End = FMath::Abs(A) > FMath::Abs(B) ? A + 8.6 : B - 8.6, Thin = 2.5;
    for (const double S : {1., -1.})
    {
        const auto Put = [&](int32 Shape, double Out, double Along, double Up, const FVector& Size)
        {
            const FVector At = bAlongY ? FVector(Mid.X + S * Out, Along, Up) : FVector(Along, Mid.Y + S * Out, Up);
            Places[Shape].Add(FTransform(FRotator(0., (bAlongY ? 0. : 90.) + (S > 0. ? 0. : 180.), 0.), At, Size) * Leaf.At);
        };
        Put(Shop::Pull, Thin + 10.4, End, Leaf.Is.Min.Z + 125., FVector::OneVector);
        Put(Shop::Plate, Thin + .45, bAlongY ? Mid.Y : Mid.X, Leaf.Is.Min.Z + 3., FVector(1., (B - A - 9.) * .01, .23));
    }
    ++Doors;
}

void UPalmShopDepth::Plan()
{
    std::vector<Shop::FLeaf> Leaves;
    for (const FLeaf& Leaf : Stock->Leaves) Leaves.push_back({Leaf.At.GetLocation().X, Leaf.At.GetLocation().Y, {Leaf.World.Min.X, Leaf.World.Max.X, Leaf.World.Min.Y, Leaf.World.Max.Y, Leaf.World.Min.Z, Leaf.World.Max.Z}});
    std::vector<Shop::FFront> All = Shop::Find(Stock->Panes, Leaves, Stock->Chairs, Stock->Walls, Stock->Flats, Fronts, Bare);
    if (bSeven) { Shop::ShareSeven(All); Shop::Divide(All, Stock->Walls, Stock->Flats, Stock->Glasses, Leaves); }
    else Shop::ShareThree(All);
    Places.SetNum(Stock->Casts.Num());
    std::vector<Shop::FPut> Puts;
    const auto Pose = [](const Shop::FPut& Put) { return FTransform(FRotator(Put.Pitch, Put.Yaw, 0.), FVector(Put.X, Put.Y, Put.Z), FVector(Put.Sx, Put.Sy, Put.Sz)); };
    for (const Shop::FFront& Each : All)
    {
        Puts.clear();
        Shop::Furnish(Each.Room, Each.Kind, bSeven, Puts);
        const FTransform Frame(FVector(Each.Is.X, (Each.Is.Y0 + Each.Is.Y1) * .5, Each.Floor));
        // Where most of a hall seems to be taken, it is one rough block that stops people, and not a thing that stands there: the walls have been measured, so it is furnished all the same.
        TArray<bool> Taken;
        int32 Stand = 0, Blocked = 0;
        TSet<int32> Gone;
        for (int32 I = 0; I < int32(Puts.size()); ++I)
        {
            const Shop::FPut& Put = Puts[I];
            bool& bTaken = Taken.Add_GetRef(false);
            const bool bFloor = FloorShop(Put.Shape);
            if ((!StandsShop(Put.Shape) && !bFloor) || Put.Z >= 1.) continue;
            FBox Is = Stock->Sizes[Put.Shape].TransformBy(Pose(Put) * Frame);
            // Nothing hangs in the air where the floor of the hall ends before its wall does.
            double Ground = 0.;
            if (!Shop::Level(Stock->Flats, Is.GetCenter().X, Is.GetCenter().Y, Each.Floor + 4., false, 8., Ground)) { Gone.Add(I); continue; }
            if (bFloor) continue;
            Is = FBox(Is.Min + FVector(6., 6., 9.), Is.Max - FVector(6., 6., 4.));
            if (Is.Min.X >= Is.Max.X || Is.Min.Y >= Is.Max.Y) continue;
            ++Stand;
            if (!Free(Is)) { bTaken = true; ++Blocked; }
        }
        const bool bRough = Blocked * 5 > Stand * 2;
        // Nothing stays in the air where what carries it is left out.
        if (bSeven)
            for (int32 I = 0; I < Taken.Num(); ++I)
            {
                if (!StandsShop(Puts[I].Shape) || !(Gone.Contains(I) || (Taken[I] && !bRough))) continue;
                const FBox Under = Stock->Sizes[Puts[I].Shape].TransformBy(Pose(Puts[I])).ExpandBy(4.);
                for (int32 K = 0; K < Taken.Num(); ++K) if (RestsShop(Puts[K].Shape) && Under.IsInsideXY(FVector(Puts[K].X, Puts[K].Y, 0.))) Gone.Add(K);
            }
        for (int32 I = 0; I < Taken.Num(); ++I)
            if (Gone.Contains(I) || (Taken[I] && !bRough)) ++Skipped; else Places[Puts[I].Shape].Add(Pose(Puts[I]) * Frame);
        if (Shade)
        {
            TPair<FPalmModel, FVector>& Foot = Stock->Feet.Emplace_GetRef(FPalmModel(), Frame.GetLocation());
            for (int32 I = 0; I < Taken.Num(); ++I)
            {
                const Shop::FPut& Put = Puts[I];
                if (Gone.Contains(I) || (Taken[I] && !bRough)) continue;
                const FTransform At = Pose(Put);
                // Corners as whoever stands before it looks down on them. FPalmModel counts to the right, up and out: -Y, Z and X.
                const auto On = [&](double X, double Y, double Z) { const FVector P = At.TransformPosition(FVector(X, Y, Z)); return FVector(-P.Y, P.Z, P.X); };
                // Bottles, cups, pails: all in the one mesh of this shop.
                for (const auto& G : DepthGoods)
                    if (G[0] == Put.Shape) Foot.Key.Quad(On(G[1] * .1, G[4] * .1, G[5] * .1 + .15), On(G[1] * .1, G[3] * .1, G[5] * .1 + .15), On(G[2] * .1, G[3] * .1, G[5] * .1 + .15), On(G[2] * .1, G[4] * .1, G[5] * .1 + .15), FVector2f(G[6] * .001f, G[8] * .001f), FVector2f(G[7] * .001f, G[9] * .001f), FPalmModel::Solid);
                // The till, the coffee machine and the glass case stand on the counter, and have theirs there.
                const bool bTop = Put.Shape == Shop::Espresso || Put.Shape == Shop::Case || Put.Shape == Shop::Till;
                if (!bTop && (!StandsShop(Put.Shape) || Put.Z >= 1.)) continue;
                const double Up = bTop ? Put.Z + .3 : DepthShadeUp;
                const FBox Own = Stock->Sizes[Put.Shape];
                const FVector Mid = Own.GetCenter(), Half = Own.GetExtent() * (1. + DepthShadeEdge * 2.);
                // The edge of the counter towards the street, 34 cm before its middle: the case stands 4 cm before that. The dark ends there and does not hang in the air.
                const double Reach = Put.Shape == Shop::Case ? FMath::Min(1., (30. - Mid.X) / Half.X) : 1.;
                const auto Corner = [&](double X, double Y) { FVector P = On(Mid.X + X * Half.X, Mid.Y + Y * Half.Y, 0.); P.Y = Up + .02 * (I % 8); return P; };
                Foot.Key.Quad(Corner(-1., 1.), Corner(-1., -1.), Corner(Reach, -1.), Corner(Reach, 1.), FVector2f(0.f, 0.f), FVector2f(1.f, float(.5 + .5 * Reach)), FPalmModel::Solid);
            }
        }
        // Doors that belong to this front, however far they stand open.
        if (Each.Room.bDoor)
            for (const FLeaf& Leaf : Stock->Leaves)
                if (FMath::Abs(Leaf.At.GetLocation().X - Each.Is.X) < 40. && Leaf.At.GetLocation().Y > Each.Is.Y0 && Leaf.At.GetLocation().Y < Each.Is.Y1) Hang(Leaf);
        ++Shops;
        ++ByKind[Each.Kind];
        UE_LOG(LogTemp, Display, TEXT("PALM_SHOP_DEPTH_AT kind=%d y=%.0f wide=%.0f deep=%.0f left=%.0f right=%.0f tall=%.0f door=%d gap=%.0f wings=%d walls=%d puts=%d stand=%d blocked=%d ours=%d sides=%d keep=%d seats=%d"), Each.Kind, Frame.GetLocation().Y, Each.Room.Half * 2., Each.Room.Deep,
            Each.Room.Left, Each.Room.Right, Each.Room.Tall, Each.Room.bDoor ? 1 : 0, Each.Room.Gap, int32(Each.Room.Wings.size()), int32(Each.Room.Walls.size()), int32(Puts.size()), Stand, Blocked,
            int32(Each.Room.bOwnLeft) + int32(Each.Room.bOwnRight), int32(Each.Room.Sides.size()), int32(Each.Room.Keep.size()), Each.Seats);
    }
    // Every other one is of the second kind. Bins stand in rows, 150 by 102 cm from one another: there it goes as on a chess board, or each would have its like behind it.
    if (Stock->bAgain)
        for (int32 K = 0; K < DepthAgainMany; ++K)
        {
            TArray<FTransform>& First = Places[DepthAgain[K]];
            TArray<FTransform> Rest;
            for (int32 I = 0; I < First.Num(); ++I)
            {
                const FVector At = First[I].GetLocation();
                const bool bSecond = DepthAgain[K] == Shop::RecordBin ? ((FMath::RoundToInt(At.X / 150.) + FMath::RoundToInt(At.Y / 102.)) & 1) != 0 : I % 2 != 0;
                (bSecond ? Places[Shop::Shapes + K] : Rest).Add(First[I]);
            }
            First = MoveTemp(Rest);
        }
}

UMaterialInterface* UPalmShopDepth::Wears(int32 Shape) const
{
    if (TubeShop(Shape)) return Tube;
    if (ShinesDay(Shape)) return DayLamp;
    if (ShinesShop(Shape)) return Lamp;
    if (!bSeven) return Skin;
    // Flowers, boards and barbers have white light, records a rosy dusk; bread, coffee and gifts stay as warm as they were.
    switch (Shape)
    {
    case Shop::FloorDark: case Shop::WallPlum: case Shop::CoverWall: case Shop::RecordBin: case Shop::DeckRecords: case Shop::SignRecords: return RoseSkin;
    case Shop::FloorClay: case Shop::WallSage: case Shop::FlowerStand: case Shop::FlowerShelf: case Shop::HangPlant: case Shop::DeckFlowers: case Shop::SignFlowers:
    case Shop::FloorChess: case Shop::WallWine: case Shop::BarberStation: case Shop::BarberChair: case Shop::DeckBarber: case Shop::SignBarber:
    case Shop::WallBeads: case Shop::TeeWall: case Shop::Boards: case Shop::Rail: case Shop::DeckSurf: case Shop::SignSurf: return DaySkin;
    default: return Skin;
    }
}

bool UPalmShopDepth::Build()
{
    const int32 At = Next++;
    if (At >= Places.Num())
    {
        // One flat thing a shop, on the floor; nothing of it in the shadow maps.
        if (!Shade || !Stock->Feet.IsValidIndex(At - Places.Num())) return true;
        const TPair<FPalmModel, FVector>& Foot = Stock->Feet[At - Places.Num()];
        UMaterialInterface* const By[] = {Shade};
        UStaticMesh* const Flat = Foot.Key.Faces.IsEmpty() ? nullptr : FPalmCast::Of(Foot.Key).Mesh(this, MakeArrayView(By));
        if (!Flat) return false;
        Kept.Add(Flat);
        UStaticMeshComponent* const Part = NewObject<UStaticMeshComponent>(Holder, NAME_None, RF_Transient);
        Holder->AddInstanceComponent(Part);
        Part->SetMobility(EComponentMobility::Movable);
        Part->SetupAttachment(Holder->GetRootComponent());
        Part->SetStaticMesh(Flat);
        Part->SetWorldLocation(Foot.Value);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetGenerateOverlapEvents(false);
        Part->SetCanEverAffectNavigation(false);
        Part->SetCastShadow(false);
        Part->SetReceivesDecals(false);
        Part->SetVisibleInRayTracing(false);
        Part->bAffectDistanceFieldLighting = false;
        Part->bAffectDynamicIndirectLighting = false;
        Part->SetTranslucentSortPriority(-4);
        Part->SetCachedMaxDrawDistance(DepthShadeFar);
        Part->RegisterComponent();
        ++Shades;
        return false;
    }
    if (Places[At].Num() == 0) return false;
    const int32 K = DepthShape(At);
    if (FParse::Param(FCommandLine::Get(), TEXT("PalmShopSurvey")) &&
        (K == Shop::CoverWall || K == Shop::RecordBin || K == Shop::DeckRecords || K == Shop::Shelves))
        for (const FTransform& Fixture : Places[At])
        {
            const FVector Centre = Fixture.GetLocation();
            UE_LOG(LogTemp, Display, TEXT("PALM_SHOP_RACK kind=%d variant=%d at=%.1f,%.1f,%.1f yaw=%.1f"),
                K, At, Centre.X, Centre.Y, Centre.Z, Fixture.Rotator().Yaw);
        }
    UMaterialInterface* const By[] = {Wears(K)};
    UStaticMesh* const Mesh = Stock->Casts[At].Mesh(this, MakeArrayView(By));
    if (!Mesh) return false;
    Kept.Add(Mesh);
    const bool bSmall = K == Shop::Till || K == Shop::Espresso || K == Shop::Case || K == Shop::CaseGlow || K == Shop::Cord || K == Shop::Hours || K == Shop::Pull || K == Shop::BarberGlow;
    if (UInstancedStaticMeshComponent* const Part = PalmTinyMany(Holder, Mesh, ShadowShop(K), false))
    {
        const float Far = bSmall ? DepthNear : DepthFar;
        Part->SetCullDistances(int32(Far * .85f), int32(Far));
        Part->AddInstances(Places[At], false, true);
        Part->RegisterComponent();
    }
    PalmCity::Did(TEXT("shop depth"));
    return false;
}

void UPalmShopDepth::Shine()
{
    // Beside the sunny street a shop is no lamp, and one sees that its lights are on; by night it is the warmest place in the row. No lamp of the engine is added.
    const float Much = FMath::Clamp(CVarDepthGlow.GetValueOnGameThread(), 0.f, 4.f);
    if (Skin) Skin->SetVectorParameterValue(TEXT("Glow"), FLinearColor(1.f, .76f, .50f) * (FMath::Lerp(.10f, .40f, NightShown) * Much));
    if (Lamp) Lamp->SetVectorParameterValue(TEXT("Glow"), FLinearColor(1.f, .78f, .50f) * (FMath::Lerp(2.2f, 5.f, NightShown) * Much));
    if (Tube) Tube->SetVectorParameterValue(TEXT("Glow"), FLinearColor::White * (FMath::Lerp(3.f, 6.5f, NightShown) * Much));
    if (DaySkin) DaySkin->SetVectorParameterValue(TEXT("Glow"), FLinearColor(.84f, .95f, 1.f) * (FMath::Lerp(.12f, .40f, NightShown) * Much));
    if (DayLamp) DayLamp->SetVectorParameterValue(TEXT("Glow"), FLinearColor(.88f, .96f, 1.f) * (FMath::Lerp(2.4f, 5.f, NightShown) * Much));
    if (RoseSkin) RoseSkin->SetVectorParameterValue(TEXT("Glow"), FLinearColor(1.f, .60f, .88f) * (FMath::Lerp(.12f, .46f, NightShown) * Much));
}

bool UPalmShopDepth::Step()
{
    UWorld& World = *GetWorld();
    switch (Stage)
    {
    case EStage::Waits:
        bSeven = CVarDepthKinds.GetValueOnGameThread() != 0;
        bStocked = CVarDepthStock.GetValueOnGameThread() != 0;
        Stock = MakeShared<FStock, ESPMode::ThreadSafe>();
        Reading = Async(EAsyncExecution::ThreadPool, [Into = Stock, bNew = bStocked, bHasRecords = bSeven]()
        {
            Into->bRead = ReadShop(TEXT("Shop.phs"), Shop::FloorDark, Into->Casts, Into->Sizes) && ReadShop(TEXT("Kinds.phs"), Shop::Shapes - Shop::FloorDark, Into->Casts, Into->Sizes) && OpenShop(TEXT("Shop_col.jpg"), DepthSide, PalmPicture::EUse::Colour, false, Into->Colour, bNew ? &Into->bWords : nullptr)
                && OpenShop(TEXT("Shop_nor.jpg"), DepthMaps, PalmPicture::EUse::Data, false, Into->Bumps) && OpenShop(TEXT("Shop_arm.jpg"), DepthMaps, PalmPicture::EUse::Data, true, Into->Mask);
            if (!Into->bRead || !bNew) return;
            PaintDepthShade(Into->Shade);
            // Goods as somebody left them. Without the file, or with one that does not fit, the old ones stay.
            TArray<FPalmCast> Casts;
            TArray<FBox> Sizes;
            Into->bAgain = ReadShop(TEXT("Restock.phs"), DepthAgainMany * 2, Casts, Sizes);
            // What the plan knows of them is the size of the old ones, and the new ones are inside that.
            if (Into->bAgain)
                for (int32 K = 0; K < DepthAgainMany; ++K)
                {
                    Into->Casts[DepthAgain[K]] = MoveTemp(Casts[K * 2]);
                    Into->Casts.Add(MoveTemp(Casts[K * 2 + 1]));
                }
            if (bHasRecords) Into->Records.Press(Into->Casts, Into->Colour, Into->Bumps, Into->Mask);
        });
        Stage = EStage::Reads;
        return true;
    case EStage::Reads:
    {
        // The new ground floors come first, as they take some walls of the map away.
        const UPalmFrontage* const Front = World.GetSubsystem<UPalmFrontage>();
        if (!Reading.IsReady() || !Black.bGround || (Front && !Front->IsSettled() && ++Waited < 3600)) return true;
        const auto Fail = [this](const TCHAR* Why) { UE_LOG(LogTemp, Display, TEXT("PALM_SHOP_DEPTH shops=0 (%s: the halls stay as the map has them)"), Why); Stock.Reset(); Stage = EStage::Nothing; return true; };
        if (!Stock->bRead) return Fail(TEXT("no files"));
        Holder = PalmTinyHolder(World);
        if (!IsValid(Holder)) return Fail(TEXT("no holder"));
        const auto Picture = [this](PalmPicture::FSizes& From) { UTexture2D* const Made = PalmPicture::Make(From, false); if (Made) Kept.Add(Made); From = {}; return Made; };
        UTexture2D* const Colour = Picture(Stock->Colour);
        UTexture2D* const Bumps = Picture(Stock->Bumps);
        UTexture2D* const Mask = Picture(Stock->Mask);
        Skin = PaintShop(this, Colour, Bumps, Mask);
        Lamp = PaintShop(this, Colour, nullptr, nullptr);
        Tube = PaintShop(this, Colour, nullptr, nullptr);
        DaySkin = PaintShop(this, Colour, Bumps, Mask);
        DayLamp = PaintShop(this, Colour, nullptr, nullptr);
        FRecordPrint& LP = Stock->Records;
        RoseSkin = LP.Used ? PaintShop(this, Picture(LP.Ink), Picture(LP.Bumps), Picture(LP.Mask))
            : PaintShop(this, Colour, Bumps, Mask);
        if (UMaterialInterface* const Stain = bStocked ? LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmDetail/M_PalmStain.M_PalmStain"), nullptr, LOAD_NoWarn | LOAD_Quiet) : nullptr)
            if (UTexture2D* const Dark = Picture(Stock->Shade))
            {
                Shade = UMaterialInstanceDynamic::Create(Stain, this);
                if (Shade) Shade->SetTextureParameterValue(TEXT("Stains"), Dark);
            }
        if (!Skin || !Lamp || !Tube || !DaySkin || !DayLamp || !RoseSkin) return Fail(TEXT("no paint"));
        Stage = EStage::Looks;
        return false;
    }
    case EStage::Looks:
        if (!Look()) return false;
        Next = 0;
        Stage = EStage::Plans;
        return false;
    case EStage::Plans:
        Plan();
        Next = 0;
        Stage = EStage::Builds;
        return false;
    case EStage::Builds:
    {
        if (!Build()) return false;
        int32 Many = 0, Tris = 0, Kinds = 0;
        for (int32 K = 0; K < Places.Num(); ++K) { Many += Places[K].Num(); Kinds += Places[K].Num() > 0; Tris += Places[K].Num() * Stock->Casts[K].Tris; }
        UE_LOG(LogTemp, Display, TEXT("PALM_SHOP_DEPTH shops=%d seven=%d cafe=%d surf=%d gift=%d records=%d flowers=%d bakery=%d barber=%d pieces=%d shapes=%d tris=%d skipped=%d fronts=%d bare=%d doors=%d walls=%d lights=0 again=%d words=%d shades=%d ms=%.0f"),
            Shops, bSeven ? 1 : 0, ByKind[Shop::Cafe], ByKind[Shop::Surf], ByKind[Shop::Gift], ByKind[Shop::Records], ByKind[Shop::Flowers], ByKind[Shop::Bakery], ByKind[Shop::Barber], Many, Kinds, Tris, Skipped, Fronts, Bare, Doors, int32(Stock->Walls.size()), Stock->bAgain ? 1 : 0, Stock->bWords ? 1 : 0, Shades, Seconds * 1000.);
        Stock.Reset();
        Places.Empty();
        Stage = EStage::Stands;
        return true;
    }
    default: return true;
    }
}

void UPalmShopDepth::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UWorld* const World = GetWorld();
    if (!World || !PalmMap::Of(World).bLanes) return;
    if (!CVarDepth.GetValueOnGameThread()) { if (Stage != EStage::Waits) Clear(); return; }
    if (Stage != EStage::Waits && (bSeven != (CVarDepthKinds.GetValueOnGameThread() != 0) || bStocked != (CVarDepthStock.GetValueOnGameThread() != 0))) Clear();      // the other arrangement, from the start
    if (Stage == EStage::Nothing || !Black.Look(World)) return;
    if (Stage != EStage::Stands)
    {
        const double From = FPlatformTime::Seconds();
        Black.Build([this]() { return Step(); });
        Seconds += FPlatformTime::Seconds() - From;
        return;
    }
    if (const float Night = NightShop(World), Now = CVarDepthGlow.GetValueOnGameThread(); FMath::Abs(Night - NightShown) > .02f || Now != MuchShown)
    {
        NightShown = Night;
        MuchShown = Now;
        Shine();
    }
}
