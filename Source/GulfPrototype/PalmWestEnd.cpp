#include "PalmWestEnd.h"

#include "PalmCityState.h"
#include "PalmMap.h"
#include "PalmMapBeachTraffic.h"
#include "PalmShopFronts.h"
#include "PalmTiny.h"
#include "PHConv.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StreamableManager.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
TAutoConsoleVariable<int32> CVarWestEnd(TEXT("palm.WestEnd"), 1, TEXT("1 = the empty streets behind the hotels have palms, lamps, benches and small lit shops. 0 = as the map has them."));
TAutoConsoleVariable<int32> CVarWestEndLights(TEXT("palm.WestEnd.Lights"), 4, TEXT("How many of the new street lamps nearest to the camera throw light, 0 to 6. The others only shine."));

TAutoConsoleVariable<int32> CVarWestEndShops(TEXT("palm.WestEnd.Shops"), 1, TEXT("1 = some shops are shut, some dim, some have a tall sign with running bulbs, and their neon moves. 0 = all are open and alike."));

struct FLaneRow { int32 Lane, Style; };
struct FPartRow { int32 Role; const TCHAR* Path; };
struct FShopRow { double X, Y; float Yaw, Over; };
// Each table ends with a row that is not one, for there may be none.
const FLaneRow Lanes[] = {
#define PALM_DRESS_LANE(Lane, Style) {Lane, Style},
#include "PalmMapBeach_Dress.inl"
    {-1, 0}};
// The roles: 0 the street lamp, its arm along its own -Y; 1 and 2 palms; 3 a bin; 4 a bench, 5 a hydrant, both facing -Y; 6 two metres of shop window that faces
// +X and runs from 0 to -Y; 7 an awning 7 m wide out along +X; 8 two metres of neon tube, laid as the window; 20 the paint of a lamp that is on; 21 a lit shop.
const FPartRow Parts[] = {
#define PALM_DRESS_PART(Role, Path) {Role, TEXT(Path)},
#include "PalmMapBeach_Dress.inl"
    {-1, nullptr}};
const FShopRow ShopRows[] = {
#define PALM_DRESS_SHOP(X, Y, Yaw, Over) {X, Y, Yaw, Over},
#include "PalmMapBeach_Dress.inl"
    {0., 0., 0.f, -2.f}};

const TCHAR* PathOf(int32 Role)
{
    for (const FPartRow& Row : Parts) if (Row.Role == Role) return Row.Path;
    return nullptr;
}

// Counted while the game runs: where the tables are empty, a look at their first rows is a constant, and the compiler finds code that is never reached.
bool HasTable()
{
    int32 Streets = 0, Pieces = 0;
    for (const FLaneRow& Row : Lanes) Streets += Row.Lane >= 0 ? 1 : 0;
    for (const FPartRow& Row : Parts) Pieces += Row.Path ? 1 : 0;
    return Streets > 0 && Pieces > 0;
}

struct FShopName { const TCHAR* Words; FLinearColor Ink, Paper; };
const FShopName Names[] = {
    {TEXT("LUCKY SUDS LAUNDRY"), {.10f, .85f, 1.f}, {.010f, .025f, .06f}},
    {TEXT("EL FARO DINER"), {1.f, .16f, .10f}, {.05f, .035f, .02f}},
    {TEXT("MOONLITE VIDEO"), {.85f, .20f, 1.f}, {.02f, .01f, .05f}},
    {TEXT("TROPIC PAWN"), {1.f, .72f, .06f}, {.03f, .01f, .01f}},
    {TEXT("NIGHT OWL LIQUOR"), {.15f, 1.f, .35f}, {.01f, .03f, .015f}},
    {TEXT("DISCO SHOES"), {1.f, .22f, .55f}, {.03f, .01f, .03f}},
    {TEXT("SUNNY'S BAIT & TACKLE"), {1.f, .80f, .25f}, {.01f, .05f, .07f}},
    {TEXT("CASA BLANCA BAKERY"), {1.f, .88f, .70f}, {.06f, .02f, .01f}},
    {TEXT("CORAL KEY RECORDS"), {1.f, .35f, .22f}, {.01f, .02f, .05f}},
    {TEXT("MAMBO BARBER"), {.20f, .55f, 1.f}, {.04f, .01f, .01f}},
    {TEXT("PELICAN HARDWARE"), {1.f, .55f, .08f}, {.015f, .02f, .03f}},
    {TEXT("GOLDEN WOK KITCHEN"), {1.f, .68f, .08f}, {.08f, .005f, .005f}},
    {TEXT("STARDUST ARCADE"), {.30f, .95f, 1.f}, {.03f, .005f, .06f}},
    {TEXT("MIRAMAR TRAVEL"), {.95f, .95f, 1.f}, {.01f, .04f, .10f}},
    {TEXT("ROSE & PALM FLOWERS"), {1.f, .40f, .65f}, {.01f, .04f, .02f}},
    {TEXT("RADIO & TV REPAIR"), {.75f, 1.f, .30f}, {.02f, .02f, .02f}}};

constexpr int32 Cells = 6;
constexpr double CellLong = 18000.;

// 45 cm wide, a window towards its own -Y.
FPalmTiny NewsBox()
{
    FPalmTiny Shape;
    Shape.Box(FVector(0., 0., 78.), FVector(23., 19., 34.), 0);
    Shape.Quad(FVector(-23., -19., 112.), FVector(23., -19., 112.), FVector(20., 12., 124.), FVector(-20., 12., 124.), 0);
    Shape.Quad(FVector(-20., 12., 124.), FVector(20., 12., 124.), FVector(23., 19., 112.), FVector(-23., 19., 112.), 0);
    Shape.Tri(FVector(-23., -19., 112.), FVector(-20., 12., 124.), FVector(-23., 19., 112.), 0);
    Shape.Tri(FVector(23., -19., 112.), FVector(20., 12., 124.), FVector(23., 19., 112.), 0);
    Shape.Box(FVector(0., -19.6, 84.), FVector(17., .8, 21.), 1);
    Shape.Box(FVector(0., -20.6, 80.), FVector(12., .5, 14.), 2);
    for (const double X : {-18., 18.}) for (const double Y : {-14., 14.}) Shape.Box(FVector(X, Y, 22.), FVector(2., 2., 22.), 1);
    return Shape;
}
// It opens towards its own +X, 110 cm wide.
FPalmTiny ShopDoor()
{
    FPalmTiny Shape;
    Shape.Box(FVector(0., 0., 113.), FVector(5., 58., 113.), 0);
    Shape.Box(FVector(5.5, 0., 108.), FVector(2., 47., 104.), 1);
    Shape.Box(FVector(7.8, 0., 140.), FVector(.6, 34., 58.), 2);
    Shape.Box(FVector(10., 38., 100.), FVector(2.5, 2., 14.), 2);
    return Shape;
}
// A rolled-down shutter before the three windows, its face towards +X.
FPalmTiny ShopShutter()
{
    FPalmTiny Shape;
    for (int32 I = 0; I < 18; ++I)
    {
        const double Low = 4. + I * 16.;
        Shape.Quad(FVector(0., -300., Low + 8.), FVector(0., 300., Low + 8.), FVector(5., 300., Low), FVector(5., -300., Low), 0);
        Shape.Quad(FVector(5., -300., Low + 16.), FVector(5., 300., Low + 16.), FVector(0., 300., Low + 8.), FVector(0., -300., Low + 8.), 0);
    }
    Shape.Box(FVector(-2., 0., 300.), FVector(14., 306., 14.), 1);
    for (const double Y : {-303., 303.}) Shape.Box(FVector(0., Y, 150.), FVector(8., 5., 150.), 1);
    Shape.Box(FVector(8., 0., 12.), FVector(3., 22., 3.), 1);
    return Shape;
}
// A tall sign that sticks out along +X, so that it is read by who comes along the street. The bulbs round it belong by turns to two paints.
constexpr double BladeIn = 24., BladeOut = 128., BladeLow = 0., BladeTop = 330.;
FPalmTiny ShopBlade()
{
    FPalmTiny Shape;
    const double Middle = (BladeIn + BladeOut) * .5, Half = (BladeOut - BladeIn) * .5;
    Shape.Box(FVector(Middle, 0., (BladeLow + BladeTop) * .5), FVector(Half, 9., (BladeTop - BladeLow) * .5), 0);
    Shape.Box(FVector(Middle + 6., 0., BladeTop + 16.), FVector(Half * .72, 9., 16.), 1);
    for (const double Z : {60., 270.}) Shape.Box(FVector(BladeIn * .5, 0., Z), FVector(BladeIn * .5, 3., 4.), 1);
    int32 Bulb = 0;
    const auto Put = [&](double X, double Z) { for (const double Y : {-12., 12.}) Shape.Box(FVector(X, Y, Z), FVector(4., 4., 4.), 2 + (Bulb & 1)); ++Bulb; };
    for (double Z = BladeLow + 10.; Z < BladeTop; Z += 23.) Put(BladeOut - 8., Z);
    for (double X = BladeOut - 28.; X > BladeIn + 10.; X -= 21.) Put(X, BladeTop - 10.);
    for (double Z = BladeTop - 20.; Z > BladeLow; Z -= 23.) Put(BladeIn + 8., Z);
    for (double X = BladeIn + 28.; X < BladeOut - 10.; X += 21.) Put(X, BladeLow + 10.);
    // An arrow under it that points at the door.
    for (const double Y : {-7., 7.})
    {
        Shape.Quad(FVector(BladeOut - 6., Y, -14.), FVector(BladeOut - 6., Y, -30.), FVector(BladeIn + 34., Y, -30.), FVector(BladeIn + 34., Y, -14.), 2);
        Shape.Tri(FVector(BladeIn + 38., Y, 0.), FVector(BladeIn + 38., Y, -44.), FVector(BladeIn - 4., Y, -22.), 3);
    }
    return Shape;
}
}

void UPalmWestEnd::Deinitialize()
{
    Holder = nullptr;        // it goes with the world, and so do they
    Pieces.Reset();
    Clear();
    Super::Deinitialize();
}

void UPalmWestEnd::Clear()
{
    if (IsValid(Holder)) Holder->Destroy();
    Holder = nullptr;
    for (AStaticMeshActor* Piece : Pieces) if (IsValid(Piece)) Piece->Destroy();
    Pieces.Reset();
    Kept.Reset();
    Shapes.Reset();
    Spots.Reset();
    Ready.Reset();
    SignsAt.Reset();
    SitesAt.Reset();
    TubesAt.Reset();
    Bulbs[0] = Bulbs[1] = INDEX_NONE;
    TubeAt = 0.;
    Heads.Reset();
    Lit.Reset();
    Best.Reset();
    ChooseAt = 0.;
    Paper = FPalmPaper();
    bPaper = bLetters = bGrounded = false;
    SkinAt = INDEX_NONE;
    Coming.Reset();
    Stage = EStage::Waits;
    Began = -1.;
    Next = Refused = Shops = 0;
    Seconds = 0.;
    for (int32& Each : Placed) Each = 0;
}

int32 UPalmWestEnd::Cell(const FVector& At) const
{
    return FMath::Clamp(FMath::FloorToInt32((At.Y + CellLong * (Cells / 2)) / CellLong), 0, Cells - 1);
}

void UPalmWestEnd::Plan()
{
    const double Ground = PalmBeachTraffic::RoadZ() + 18.;
    FRandomStream Dice(88);
    for (const FLaneRow& Row : Lanes)
    {
        if (Row.Lane < 0 || Row.Lane >= PalmBeachTraffic::LaneCount()) continue;
        const ph::traffic::GraphLane& Lane = PalmBeachTraffic::Lane(Row.Lane);
        FVector A = PH::ToUE(Lane.a), B = PH::ToUE(Lane.b);
        A.Z = B.Z = Ground;
        const double Long = FVector::Dist(A, B);
        if (Long < 2000.) continue;
        const FVector Way = (B - A) / Long, Right(-Way.Y, Way.X, 0.);
        const FQuat ToRoad = FRotator(0., Way.Rotation().Yaw, 0.).Quaternion();         // -Y of a thing looks at the road
        // Along the street in the city's own measure, so that the two sides know of each other: the lamps stand by turns.
        const double Sign = Way.Y + Way.X > 0. ? 1. : -1.;
        const FVector Street = Way * Sign;
        const double From = Street | A;
        const auto At = [&](double Metre, double Out) { return A + Way * ((Metre - From) * Sign) + Right * (560. + Out); };
        const double Low = FMath::Min(From, Street | B) + 800., High = FMath::Max(From, Street | B) - 800.;
        const auto Each = [&](double Step, double Shift, auto&& Do) { for (double M = FMath::CeilToDouble((Low - Shift) / Step) * Step + Shift; M < High; M += Step) Do(M); };
        // Every 15 m a palm, half way between them by turns a lamp or none, and what is small a quarter of the way: none stands in another. Style 1 has lamps already.
        if (Row.Style == 0) Each(3000., Sign > 0. ? 0. : 1500., [&](double M) { Spots.Add({Lamp, FTransform(ToRoad, At(M, 60.))}); });
        Each(1500., 750., [&](double M)
        {
            const FTransform Tree(FRotator(0., Dice.FRandRange(0.f, 360.f), 0.), At(M + Dice.FRandRange(-90.f, 90.f), 110.), FVector(Dice.FRandRange(.9f, 1.15f)));
            Spots.Add({Dice.FRand() < .5f ? PalmA : PalmB, Tree});
        });
        Each(2250., 375., [&](double M)
        {
            const float Pick = Dice.FRand();
            if (Pick < .30f)
            {
                Spots.Add({Bench, FTransform(ToRoad, At(M, 130.))});
                Spots.Add({Bin, FTransform(ToRoad, At(M + 190., 110.))});
            }
            else if (Pick < .45f) Spots.Add({Bin, FTransform(ToRoad, At(M, 100.))});
            else if (Pick < .60f) Spots.Add({Plug, FTransform(ToRoad, At(M, 70.))});
            else if (Pick < .85f)
            {
                const int32 First = Dice.RandRange(0, 2), Many = Dice.RandRange(1, 3);
                for (int32 I = 0; I < Many; ++I) Spots.Add({EKind(BoxA + (First + I) % 3), FTransform(ToRoad, At(M + I * 56., 95.))});
            }
        });
    }
}

bool UPalmWestEnd::Load()
{
    const int32 Kind = Shapes.Num();
    if (Kind >= Kinds) return true;
    const auto Paint = [this](const FLinearColor& Tint, float Rough) { UMaterialInterface* const Made = PalmTinyPaint(this, Tint, Rough); Kept.Add(Made); return Made; };
    UStaticMesh* Shape = nullptr;
    static const int32 Roles[Kinds] = {0, 1, 2, 3, 4, 5, -1, -1, -1, 6, 7, 8, 8, 8, -1, -1, -1, -1, 6, -2};
    if (Roles[Kind] >= 0)
    {
        const TCHAR* const Path = PathOf(Roles[Kind]);
        Shape = Path ? LoadObject<UStaticMesh>(nullptr, Path) : nullptr;
    }
    else if (Roles[Kind] == -2) Shape = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    else if (Kind == Door) Shape = ShopDoor().Make(this, {Paint({.02f, .02f, .025f}, .5f), Paint({.03f, .16f, .17f}, .45f), Paint({.55f, .42f, .20f}, .2f)});
    else if (Kind == Board)
    {
        FPalmTiny Back;
        Back.Box(FVector(0., 0., 0.), FVector(6., 330., 47.), 0);
        Shape = Back.Make(this, {Paint({.02f, .02f, .024f}, .6f)});
    }
    else if (Kind == Shutter) Shape = ShopShutter().Make(this, {Paint({.27f, .28f, .28f}, .5f), Paint({.10f, .10f, .11f}, .5f)});
    else if (Kind == Blade)
    {
        UMaterialInterface* const Panel = Paint({.05f, .012f, .03f}, .45f);
        UMaterialInterface* const Frame = Paint({.45f, .30f, .06f}, .35f);
        UMaterialInterface* Lamps[2] = {};
        for (int32 I = 0; I < 2; ++I) { Lamps[I] = PalmTinyLight(this, FLinearColor(9.f, 5.2f, 1.6f)); Bulbs[I] = Kept.Add(Lamps[I]); }
        Shape = ShopBlade().Make(this, {Panel, Frame, Lamps[0], Lamps[1]});
    }
    else
    {
        const FLinearColor Tints[3] = {{.50f, .05f, .03f}, {.04f, .13f, .40f}, {.62f, .40f, .04f}};
        Shape = NewsBox().Make(this, {Paint(Tints[Kind - BoxA], .4f), Paint({.03f, .03f, .035f}, .5f), Paint({.62f, .60f, .54f}, .8f)});
    }
    Shapes.Add(Shape);
    PalmCity::Did(TEXT("street piece"));
    return Shapes.Num() >= Kinds;
}

// Eight a frame: down to the ground, and not into anything that stands there already.
void UPalmWestEnd::Place()
{
    if (Ready.Num() == 0) Ready.SetNum(Cells * Kinds);
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmWestEnd), false);
    FCollisionObjectQueryParams Solid(ECC_WorldStatic);
    Solid.AddObjectTypesToQuery(ECC_WorldDynamic);
    for (int32 Left = 8; Left > 0 && Next < Spots.Num(); --Left)
    {
        FSpot& Spot = Spots[Next++];
        FVector At = Spot.At.GetLocation();
        FHitResult Hit;
        const bool bGood = GetWorld()->LineTraceSingleByObjectType(Hit, At + FVector(0., 0., 250.), At - FVector(0., 0., 80.), FCollisionObjectQueryParams(ECC_WorldStatic), Query)
            && !Hit.bStartPenetrating && Hit.ImpactNormal.Z > .95 && !PalmBeachTraffic::OnCarriageway(At.X, At.Y)
            && !GetWorld()->OverlapAnyTestByObjectType(Hit.ImpactPoint + FVector(0., 0., 95.), FQuat::Identity, Solid, FCollisionShape::MakeSphere(Spot.Kind == PalmA || Spot.Kind == PalmB ? 80.f : 45.f), Query);
        if (!bGood) { ++Refused; continue; }
        At.Z = Hit.ImpactPoint.Z;
        Spot.At.SetLocation(At);
        if (!Shapes[Spot.Kind]) { ++Refused; continue; }
        ++Placed[Spot.Kind];
        const int32 First = Cell(At) * Kinds;
        Ready[First + Spot.Kind].Add(Spot.At);
        if (Spot.Kind == PalmA || Spot.Kind == PalmB) Ready[First + Trunk].Add(FTransform(FQuat::Identity, At + FVector(0., 0., 150.), FVector(.35, .35, 3.)));
        if (Spot.Kind == Lamp) Heads.Add(Spot.At.TransformPosition(FVector(0., -450., 750.)));
    }
    if (Next < Spots.Num()) return;

    // The shops. The walls of these houses stop nothing, so their places are measured, and only the ground in front is asked for.
    for (FPalmShopSite& Shop : SitesAt)
    {
        const FQuat Turn = Shop.At.GetRotation();
        FVector Wall = Shop.At.GetLocation();
        FHitResult Hit;
        const FVector Front = Wall + Turn.GetForwardVector() * 110.;
        if (GetWorld()->LineTraceSingleByObjectType(Hit, Front + FVector(0., 0., 200.), Front - FVector(0., 0., 100.), FCollisionObjectQueryParams(ECC_WorldStatic), Query) && Hit.ImpactNormal.Z > .95) Wall.Z = Hit.ImpactPoint.Z;
        Shop.At.SetLocation(Wall);
        const auto Put = [&](EKind Kind, const FVector& Local) { if (Shapes[Kind]) { Ready[Cell(Wall) * Kinds + Kind].Add(FTransform(Turn, Wall + Turn.RotateVector(Local))); ++Placed[Kind]; } };
        const int32 Row = Shop.Row, Lot = Shop.Lot;
        const bool bShut = Lot == 0, bDim = Lot == 1 || Lot == 4;
        if (!bFronts)
        {
            for (const double Y : {300., 100., -100.}) Put(bShut || bDim ? Dim : Window, FVector(21.5, Y, 0.));
            Put(Awning, FVector(20., 0., 310.));
            if (bShut) Put(Shutter, FVector(29., 0., 0.));
            else Put(Door, FVector(24., Row % 2 ? 200. : -200., 0.));
        }
        if (Shop.Over >= 0.f)
        {
            Put(Board, FVector(Shop.Over + 6., 0., 445.));
            if (!bShut) for (const double Y : {301., 100., -101.}) Put(EKind(StripA + Row * 2 % 3), FVector(Shop.Over, Y, 499.));
            SignsAt.Add({FTransform(Turn, Wall + Turn.RotateVector(FVector(Shop.Over + 12.6, 0., 445.))), Shop.Trade});
            if (bVaried && (Lot == 2 || Lot == 5 || Lot == 6))
            {
                // Higher up the ledge of the house runs through it and cuts its first letters off.
                const FVector Side(Shop.Over, Row % 2 ? 352. : -352., bFronts ? 368. : 530.);
                Put(Blade, Side);
                SignsAt.Add({FTransform(Turn, Wall + Turn.RotateVector(Side)), SignsAt.Last().Words, true});
            }
        }
        ++Shops;
    }
    bGrounded = true;
    Spots.Empty();
    Next = 0;
    Stage = EStage::Paints;
}

void UPalmWestEnd::Survey()
{
    int32 Row = 0;
    for (const FShopRow& Shop : ShopRows)
    {
        if (Shop.Over < -1.5f) continue;
        FPalmShopSite& Site = SitesAt.AddDefaulted_GetRef();
        Site.At = FTransform(FRotator(0., Shop.Yaw, 0.).Quaternion(), FVector(Shop.X, Shop.Y, PalmBeachTraffic::RoadZ() + 18.));
        Site.Row = Row;
        // One in seven is shut, and two of the others have little light. They are strewn, but the same in every game.
        Site.Lot = bVaried ? (Row * 11 + Row / 7) % 7 : 6;
        Site.Trade = (Row * 5 + Row / 16) % int32(UE_ARRAY_COUNT(Names));
        Site.Over = Shop.Over;
        ++Row;
    }
    ++Risen;
    // The quarters are the blocks in the order the table names them, one side of each street, as UPalmStreetStrings counts what it hangs up.
    struct FBlock { FVector A, B; };
    TArray<FBlock> Blocks;
    for (const FLaneRow& Lane : Lanes)
    {
        if (Lane.Lane < 0 || Lane.Lane >= PalmBeachTraffic::LaneCount()) continue;
        const ph::traffic::GraphLane& Is = PalmBeachTraffic::Lane(Lane.Lane);
        const FVector A = PH::ToUE(Is.a), B = PH::ToUE(Is.b);
        if (FVector::Dist2D(A, B) >= 2000. && (B.X - A.X) + (B.Y - A.Y) > 0.) Blocks.Add({A, B});
    }
    for (FPalmShopSite& Site : SitesAt)
    {
        const FVector At = Site.At.GetLocation(), Right = -Site.At.GetUnitAxis(EAxis::Y), Out = Site.At.GetUnitAxis(EAxis::X);
        double Least = TNumericLimits<double>::Max();
        for (int32 I = 0; I < Blocks.Num(); ++I)
            if (const double Off = FMath::PointDistToSegmentSquared(FVector(At.X, At.Y, 0.), FVector(Blocks[I].A.X, Blocks[I].A.Y, 0.), FVector(Blocks[I].B.X, Blocks[I].B.Y, 0.)); Off < Least) { Least = Off; Site.Quarter = I % 6; }
        for (const FPalmShopSite& Other : SitesAt)
        {
            const FVector To = Other.At.GetLocation() - At;
            const double Along = To | Right, Off = To | Out;
            // On the same wall, or it is another house, and nobody has measured what is between them.
            if (&Other != &Site && Along > 600. && Along < 1450. && FMath::Abs(Off) < 4.) Site.Gap = float(Along - 612.);
        }
    }
}

// Many of a shape in one part are a wall to a car. One that stands by itself gives way, for the keeper of the map's small things knows its mesh.
void UPalmWestEnd::Stand(EKind Kind, const FTransform& At)
{
    FActorSpawnParameters Spawn;
    Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    Spawn.ObjectFlags |= RF_Transient;
    AStaticMeshActor* const Piece = GetWorld()->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), At, Spawn);
    if (!Piece) return;
    Pieces.Add(Piece);
    UStaticMeshComponent* const Part = Piece->GetStaticMeshComponent();
    Part->SetMobility(EComponentMobility::Movable);
    Part->SetCanEverAffectNavigation(false);
    Part->SetReceivesDecals(false);
    Part->SetVisibleInRayTracing(false);
    Part->bAffectDistanceFieldLighting = false;
    Part->bAffectDynamicIndirectLighting = false;
    Part->SetCollisionProfileName(TEXT("BlockAll"));
    Part->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
    Part->SetCullDistance(7000.f);
    Part->SetStaticMesh(Shapes[Kind]);
}

// One part a frame, or a few pieces.
void UPalmWestEnd::PutUp()
{
    while (Next < Ready.Num() && Ready[Next].Num() == 0) ++Next;
    if (Next >= Ready.Num()) { Ready.Empty(); Next = 0; Stage = EStage::Signs; return; }
    const EKind Kind = EKind(Next % Kinds);
    if (Kind == Bin || Kind == Bench)
    {
        for (int32 Left = 4; Left > 0 && Ready[Next].Num(); --Left) Stand(Kind, Ready[Next].Pop());
        PalmCity::Did(TEXT("street piece"), 4);
        return;
    }
    TArray<FTransform>& At = Ready[Next++];
    UInstancedStaticMeshComponent* Part = nullptr;
    const bool bPalm = Kind == PalmA || Kind == PalmB;
    if (!bPalm) Part = PalmTinyMany(Holder, Shapes[Kind], Kind != Window && Kind != Dim && Kind != Trunk && !(Kind >= StripA && Kind <= StripC), false);
    else
    {
        // It has coarser shapes for far away, but not the kind of mesh that thins out by itself: this sort of part picks them by the group.
        Part = NewObject<UHierarchicalInstancedStaticMeshComponent>(Holder, NAME_None, RF_Transient);
        Holder->AddInstanceComponent(Part);
        Part->SetMobility(EComponentMobility::Movable);
        Part->SetCanEverAffectNavigation(false);
        Part->SetStaticMesh(Shapes[Kind]);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetGenerateOverlapEvents(false);
        Part->SetVisibleInRayTracing(false);
        Part->bAffectDistanceFieldLighting = false;
        Part->SetupAttachment(Holder->GetRootComponent());
        Part->SetWorldPositionOffsetDisableDistance(4500);
        Part->ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Static;     // the wind in the leaves does not draw the shadow anew
    }
    if (!Part) return;
    if (Kind == Lamp || Kind == Trunk || (Kind >= Plug && Kind <= BoxC))
    {
        // The boxes have no body of their own.
        const bool bBody = Kind < BoxA || Kind == Trunk;
        if (bBody) Part->SetCollisionProfileName(TEXT("BlockAll"));
        Part->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
    }
    if (Kind == Trunk) Part->SetHiddenInGame(true);
    Part->bAffectDynamicIndirectLighting = Kind == Window || Kind == Dim || Kind == Awning || (Kind >= StripA && Kind <= StripC);
    const int32 Far = bPalm || Kind == Lamp ? 16000 : Kind >= Window ? 14000 : 7000;
    if (Kind != Trunk) Part->SetCullDistances(Far - 1500, Far);
    const auto Wear = [&](int32 Slot, UMaterialInterface* Skin) { if (Skin && Slot >= 0 && Slot < Part->GetNumMaterials()) Part->SetMaterial(Slot, Skin); };
    if (Kind == Lamp && PathOf(20)) Wear(1, LoadObject<UMaterialInterface>(nullptr, PathOf(20)));
    if (Kind == Window || Kind == Dim)
    {
        UMaterialInterface* Room = PathOf(21) ? LoadObject<UMaterialInterface>(nullptr, PathOf(21)) : nullptr;
        if (Room)
        {
            // With all its light the room behind the pane is one white patch. In the dim ones the lamp over the till is all that is left on.
            UMaterialInstanceDynamic* const Low = UMaterialInstanceDynamic::Create(Room, this);
            float Is = 6.f;
            Room->GetScalarParameterValue(TEXT("Brightness"), Is);
            Low->SetScalarParameterValue(TEXT("Brightness"), Is * (Kind == Dim ? .1f : .36f));
            Kept.Add(Low);
            Room = Low;
        }
        Wear(Part->GetNumMaterials() - 1, Room);
        // The plaster of the map's wall cannot be used on many at once.
        const FLinearColor Tints[Cells] = {{.42f, .30f, .24f}, {.20f, .33f, .33f}, {.45f, .36f, .22f}, {.40f, .22f, .24f}, {.26f, .30f, .40f}, {.40f, .38f, .32f}};
        UMaterialInterface* const Wall = PalmTinyPaint(this, Tints[(Next - 1) / Kinds], .85f);
        Kept.Add(Wall);
        Wear(0, Wall);
    }
    if (Kind >= StripA && Kind <= StripC)
    {
        const FLinearColor Tints[3] = {{1.f, .10f, .45f}, {.05f, .80f, 1.f}, {1.f, .38f, .05f}};
        UMaterialInterface* const Own = Part->GetMaterial(0);
        UMaterialInstanceDynamic* const Tube = Own ? UMaterialInstanceDynamic::Create(Own, this) : nullptr;
        if (Tube)
        {
            Tube->SetVectorParameterValue(TEXT("Color"), Tints[Kind - StripA]);
            Tube->SetScalarParameterValue(TEXT("Brightness"), 9.f);
        }
        const int32 Place = Kept.Add(Tube);
        if (Tube) TubesAt.Add({Place, Kind - StripA, (Next - 1) / Kinds});
        Wear(0, Tube);
    }
    Part->AddInstances(At, false, true);
    Part->RegisterComponent();
    PalmCity::Did(TEXT("street part"), At.Num());
}

// All signs of a cell are one mesh with one picture.
bool UPalmWestEnd::Signs()
{
    if (SkinAt == INDEX_NONE && SignsAt.Num() && bLetters)
    {
        if (!Paper.IsReady()) return false;
        UTexture2D* const Picture = Paper.Finish();
        UMaterialInterface* const Skin = FPalmPaper::Skin(this, Picture, 3.f);
        Kept.Add(Picture);
        if (Skin) SkinAt = Kept.Add(Skin);
        else bLetters = false;
        return true;
    }
    if (SkinAt == INDEX_NONE || Next >= Cells) { Next = 0; Stage = EStage::Stands; return true; }
    UMaterialInterface* const Skin = Cast<UMaterialInterface>(Kept[SkinAt]);
    const int32 C = Next++;
    FPalmTiny Shape;
    FVector Middle = FVector::ZeroVector;
    int32 Many = 0;
    for (const FSign& Sign : SignsAt) if (Cell(Sign.At.GetLocation()) == C) { Middle += Sign.At.GetLocation(); ++Many; }
    if (Many == 0) return true;
    Middle /= Many;
    for (const FSign& Sign : SignsAt)
    {
        if (Cell(Sign.At.GetLocation()) != C) continue;
        if (Sign.bBlade)
        {
            // The words run down the tall sign, and are read from both ends of the street.
            const auto B = [&](double X, double Y, double Z) { return Sign.At.TransformPosition(FVector(X, Y, Z)) - Middle; };
            for (const double Side : {-1., 1.})
            {
                // Seen from its own +Y side the way out from the wall is on the right. Turned by a quarter, the words begin at the top and their feet are on the left.
                const double Head = Side > 0. ? 108. : 44., Foot = Side > 0. ? 44. : 108.;
                Shape.Quad(B(Head, Side * 10.2, 312.), B(Head, Side * 10.2, 22.), B(Foot, Side * 10.2, 22.), B(Foot, Side * 10.2, 312.), 0);
                for (int32 T = Shape.Tris.Num() - 2; T < Shape.Tris.Num(); ++T)
                    for (FVector2f& Uv : Shape.Tris[T].Uv) Uv.Y = (Uv.Y + Sign.Words) / float(UE_ARRAY_COUNT(Names));
            }
            continue;
        }
        // Who looks at it from the street has the wall's +Y on the left.
        const auto P = [&](double Y, double Z) { return Sign.At.TransformPosition(FVector(0., Y, Z)) - Middle; };
        Shape.Quad(P(320., 40.), P(-320., 40.), P(-320., -40.), P(320., -40.), 0);
        for (int32 T = Shape.Tris.Num() - 2; T < Shape.Tris.Num(); ++T)
            for (FVector2f& Uv : Shape.Tris[T].Uv) Uv.Y = (Uv.Y + Sign.Words) / float(UE_ARRAY_COUNT(Names));
    }
    UStaticMesh* const Mesh = Shape.Make(this, {Skin});
    if (!Mesh) return true;
    Kept.Add(Mesh);
    UStaticMeshComponent* const Part = NewObject<UStaticMeshComponent>(Holder, NAME_None, RF_Transient);
    Holder->AddInstanceComponent(Part);
    Part->SetMobility(EComponentMobility::Movable);
    Part->SetStaticMesh(Mesh);
    Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Part->SetGenerateOverlapEvents(false);
    Part->SetCanEverAffectNavigation(false);
    Part->SetCastShadow(false);
    Part->SetReceivesDecals(false);
    Part->SetVisibleInRayTracing(false);
    Part->bAffectDistanceFieldLighting = false;
    Part->bAffectDynamicIndirectLighting = false;
    Part->SetupAttachment(Holder->GetRootComponent());
    Part->SetRelativeLocation(Middle);
    Part->SetCullDistance(26000.f);
    Part->RegisterComponent();
    return true;
}

void UPalmWestEnd::Lights(float DeltaSeconds)
{
    const UWorld* const World = GetWorld();
    const APlayerController* const PC = World->GetFirstPlayerController();
    if (!PC || !PC->PlayerCameraManager || Heads.Num() == 0) return;
    // Where the frames come late half of them do, until it is well again.
    bFew = PalmCity::Now(World).Late > (bFew ? .08f : .2f);
    const int32 Asked = FMath::Clamp(CVarWestEndLights.GetValueOnGameThread(), 0, 6), Many = bFew ? (Asked + 1) / 2 : Asked;
    const double Now = World->GetTimeSeconds();
    bool bBusy = false;
    for (const FLight& Each : Lit) bBusy |= Each.Level > 0.f && Each.Level < 1.f;
    if (Now < ChooseAt && !bBusy) return;

    // Which lamps are to throw light: the nearest to a place before the camera, while the map's own lamps are on.
    if (Now >= ChooseAt)
    {
        ChooseAt = Now + .25;
        Best.Reset();
        const FPalmCityState& Sky = PalmCity::Now(World);
        if (!UPalmMapStage::DayRaised(World) && (!Sky.bWeather || Sky.Darkness > .1f))
        {
            const FVector Near = PC->PlayerCameraManager->GetCameraLocation() + PC->PlayerCameraManager->GetCameraRotation().Vector().GetSafeNormal2D() * 1200.;
            TArray<TPair<double, int32>, TInlineAllocator<64>> By;
            for (int32 I = 0; I < Heads.Num(); ++I) if (const double Off = FVector::DistSquared2D(Heads[I], Near); Off < FMath::Square(9000.)) By.Emplace(Off, I);
            By.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key < B.Key; });
            for (int32 I = 0; I < FMath::Min(Many, By.Num()); ++I) Best.Add(By[I].Value);
        }
    }
    while (Lit.Num() < Many && Best.Num() > Lit.Num())
    {
        USpotLightComponent* const Part = NewObject<USpotLightComponent>(Holder, NAME_None, RF_Transient);
        Holder->AddInstanceComponent(Part);
        Part->SetMobility(EComponentMobility::Movable);
        Part->SetupAttachment(Holder->GetRootComponent());
        // As the lamps of the map, but without a shadow.
        Part->SetIntensityUnits(ELightUnits::Candelas);
        Part->SetIntensity(0.f);
        Part->SetLightColor(FColor(255, 233, 151));
        Part->SetAttenuationRadius(1800.f);
        Part->SetInnerConeAngle(55.f);
        Part->SetOuterConeAngle(80.f);
        Part->SetCastShadows(false);
        Part->SetRelativeRotation(FRotator(-90., 0., 0.));
        Part->MaxDrawDistance = 14000.f;
        Part->MaxDistanceFadeRange = 3000.f;
        Part->SetVisibility(false);
        Part->RegisterComponent();
        Lit.Add({Part});
        break;                  // one a time
    }
    for (FLight& Each : Lit)
    {
        USpotLightComponent* const Part = Each.Part.Get();
        if (!Part) continue;
        const bool bStays = Each.Lamp != INDEX_NONE && Best.Contains(Each.Lamp);
        if (!bStays && Each.Level <= 0.f)
        {
            Each.Lamp = INDEX_NONE;
            for (const int32 Want : Best)
                if (!Lit.ContainsByPredicate([Want](const FLight& L) { return L.Lamp == Want; })) { Each.Lamp = Want; break; }
            if (Each.Lamp == INDEX_NONE) continue;
            Part->SetWorldLocation(Heads[Each.Lamp]);
            Part->SetVisibility(true);
            Each.Level = .01f;
            continue;
        }
        const float Was = Each.Level;
        Each.Level = FMath::Clamp(Each.Level + (bStays ? 1.f : -1.f) * DeltaSeconds / .3f, 0.f, 1.f);
        if (Each.Level == Was) continue;
        Part->SetIntensity(250.f * Each.Level);
        if (Each.Level > 0.f) continue;
        Part->SetVisibility(false);
        Each.Lamp = INDEX_NONE;         // should it be chosen again, it is lit anew
    }
}

void UPalmWestEnd::Tubes(double Now)
{
    const APlayerController* const PC = GetWorld()->GetFirstPlayerController();
    if (Now < TubeAt || !PC || !PC->PlayerCameraManager) return;
    TubeAt = Now + 1. / 15.;
    const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
    // From the sea nobody sees any of this.
    if (SignsAt.Num() == 0 || !SignsAt.ContainsByPredicate([&](const FSign& Sign) { return FVector::DistSquared2D(Sign.At.GetLocation(), Eye) < FMath::Square(15000.); })) return;
    const float Show = UPalmMapStage::DayRaised(GetWorld()) ? 0.f : FMath::Lerp(.5f, 1.f, PalmCity::Dark(GetWorld()));
    const int32 Here = Cell(Eye);
    for (FTube& Tube : TubesAt)
    {
        if (FMath::Abs(Tube.Cell - Here) > 1) continue;
        const double Clock = Now + Tube.Cell * 1.3;
        float Part = 1.f;
        if (Tube.Kind == 0) Part = FMath::Fmod(Clock, 1.6) < .8 ? 1.2f : .35f;
        else if (Tube.Kind == 1) Part = .75f + .45f * float(FMath::Sin(Clock * 2.1));
        else { const double Beat = FMath::Fmod(Clock, 11.); Part = Beat > 8.2 && Beat < 9.4 && FMath::Fmod(Clock * 11., 1.) < .5 ? .15f : 1.f; }
        const float Want = 9.f * FMath::Lerp(1.f, Part, Show);
        if (FMath::Abs(Want - Tube.Shown) < .1f) continue;
        Tube.Shown = Want;
        if (UMaterialInstanceDynamic* const Paint = Cast<UMaterialInstanceDynamic>(Kept[Tube.Paint])) Paint->SetScalarParameterValue(TEXT("Brightness"), Want);
    }
    const bool bOdd = FMath::Fmod(Now, .5) < .25;
    for (int32 I = 0; I < 2; ++I)
        if (UMaterialInstanceDynamic* const Lamp = Kept.IsValidIndex(Bulbs[I]) ? Cast<UMaterialInstanceDynamic>(Kept[Bulbs[I]]) : nullptr)
            Lamp->SetVectorParameterValue(TEXT("Glow"), FLinearColor(9.f, 5.2f, 1.6f) * (Show <= 0.f ? .15f : bOdd == (I == 1) ? 1.f : .12f));
}

bool UPalmWestEnd::Raise()
{
    switch (Stage)
    {
    case EStage::Waits:
    {
        if (!HasTable())
        {
            UE_LOG(LogTemp, Display, TEXT("PALM_WESTEND no table"));
            Stage = EStage::Nothing;
            break;
        }
        Holder = PalmTinyHolder(*GetWorld());
        if (!Holder) { Stage = EStage::Nothing; break; }
        bVaried = CVarWestEndShops.GetValueOnGameThread() != 0;
        UPalmShopFronts* const Fronts = GetWorld()->GetSubsystem<UPalmShopFronts>();
        bFronts = Fronts && Fronts->IsWanted();
        Plan();
        Survey();
        TArray<FSoftObjectPath> Paths;
        for (const FPartRow& Row : Parts) if (Row.Path && Row.Role <= 21) Paths.Emplace(FString(Row.Path));      // the others are for other things
        Coming = UAssetManager::GetStreamableManager().RequestAsyncLoad(MoveTemp(Paths));
        Stage = EStage::Loads;
        break;
    }
    case EStage::Loads:
        // The graphics card is waited for once, for the words on the signs: as early as can be.
        if (!bPaper)
        {
            TArray<FPalmPaperLine> Lines;
            for (const FShopName& Each : Names) Lines.Add({Each.Words, Each.Ink, Each.Paper});
            bPaper = true;
            PalmCity::Did(TEXT("shop signs"));
            bLetters = Paper.Draw(*GetWorld(), Lines, FIntPoint(1024, 128));
            break;
        }
        if (Coming.IsValid() && !Coming->HasLoadCompleted() && !Coming->WasCanceled()) return true;
        if (Load()) Stage = EStage::Places;
        break;
    case EStage::Places:
        if (!Black.bGround) return true;
        Place();
        break;
    case EStage::Paints:
        PutUp();
        break;
    case EStage::Signs:
        if (!Signs()) return true;
        break;
    default:
        break;
    }
    return Stage == EStage::Stands || Stage == EStage::Nothing;
}

void UPalmWestEnd::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UWorld* const World = GetWorld();
    if (!CVarWestEnd.GetValueOnGameThread())
    {
        if (Stage != EStage::Waits && Stage != EStage::Nothing) Clear();
        return;
    }
    if (Stage == EStage::Nothing || !PalmMap::Of(World).bLanes || !Black.Look(World)) return;
    if (Stage != EStage::Waits && !IsValid(Holder)) { Clear(); return; }
    if (Stage == EStage::Stands)
    {
        if (Black.bNow || World->IsPaused()) return;
        UPalmShopFronts* const Fronts = World->GetSubsystem<UPalmShopFronts>();
        if (bVaried != (CVarWestEndShops.GetValueOnGameThread() != 0) || bFronts != (Fronts && Fronts->IsWanted())) { Clear(); return; }
        Lights(DeltaSeconds);
        if (bVaried) Tubes(World->GetTimeSeconds());
        return;
    }
    if (Stage == EStage::Waits && !Black.bNow)
    {
        if (Began < 0.) Began = World->GetTimeSeconds();
        if (World->GetTimeSeconds() < Began + 2.) return;
    }
    const double From = FPlatformTime::Seconds();
    Black.Build([this]() { return Raise(); });
    Seconds += FPlatformTime::Seconds() - From;
    if (Stage != EStage::Stands) return;
    Coming.Reset();         // what stands holds its mesh itself
    FString Missing;
    for (int32 K = 0; K < Shapes.Num(); ++K) if (!Shapes[K]) Missing += FString::Printf(TEXT(" %d"), K);
    UE_LOG(LogTemp, Display, TEXT("PALM_WESTEND done lamps=%d palms=%d bits=%d shops=%d signs=%d refused=%d missing=%s ms=%.0f shut=%d blades=%d"),
        Placed[Lamp], Placed[PalmA] + Placed[PalmB], Placed[Bin] + Placed[Bench] + Placed[Plug] + Placed[BoxA] + Placed[BoxB] + Placed[BoxC], Shops, SignsAt.Num(), Refused,
        Missing.IsEmpty() ? TEXT("none") : *Missing, Seconds * 1000., Placed[Shutter], Placed[Blade]);
}
