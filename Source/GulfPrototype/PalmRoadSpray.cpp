#include "PalmRoadSpray.h"
#include "PalmMapBeachTraffic.h"
#include "PalmRide.h"
#include "PalmSound.h"
#include "PalmStreetWater.h"
#include "PalmTyre.h"
#include "PalmVehicle.h"

#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"

namespace PalmSprayShape
{
TAutoConsoleVariable<float> CVarSpray(TEXT("palm.Weather.Spray"), 1.f,
    TEXT("The mist and the sheets of water that wheels throw up on a wet street, and the drops round his own shoes: how strong; 0 = none, as before."), ECVF_Default);

TAutoConsoleVariable<int32> CVarSprayNight(TEXT("palm.Weather.Spray.Night"), 1,
    TEXT("1 = by night the mist behind the wheels is as dim as the street round it, and red where it hangs before the tail lamps. 0 = as before: a white heart at every wheel, as if a lamp were in it."), ECVF_Default);

constexpr double Reach = 6500.;
constexpr float HalfLong = 230.f, HalfWide = 90.f, Axle = 140.f, Track = 74.f;      // of the car the mist is made for; for the others it is stretched
constexpr float SheetLife = .42f, CrownLife = .28f;
constexpr float Slowest = 260.f, Full = 1100.f;             // cm/s: the traffic of the town goes six metres a second, and that must be seen already
constexpr double Flies = 260.;                              // so high over the road a car has left it

// Soft spots of light in one mesh. The material makes a round spot of the texture coordinates, bright in the middle of the picture: a corner says with them how bright it is.
struct FSpots
{
    FMeshDescription Description;
    FPolygonGroupID Group, Lamps = FPolygonGroupID(INDEX_NONE);     // the second, if there is one: what the tail lamps light

    FSpots()
    {
        FStaticMeshAttributes At(Description);
        At.Register();
        At.GetVertexInstanceUVs().SetNumChannels(1);
        Group = Description.CreatePolygonGroup();
        At.GetPolygonGroupMaterialSlotNames()[Group] = TEXT("Spray");
    }

    void AddLamps()
    {
        Lamps = Description.CreatePolygonGroup();
        FStaticMeshAttributes(Description).GetPolygonGroupMaterialSlotNames()[Lamps] = TEXT("Lamps");
    }

    FVertexInstanceID Corner(const FVector& Where, const FVector3f& Normal, float Bright)
    {
        FStaticMeshAttributes At(Description);
        const FVertexID Vertex = Description.CreateVertex();
        At.GetVertexPositions()[Vertex] = FVector3f(Where);
        const FVertexInstanceID V = Description.CreateVertexInstance(Vertex);
        At.GetVertexInstanceNormals()[V] = Normal;
        At.GetVertexInstanceTangents()[V] = FVector3f(1.f, 0.f, 0.f);
        At.GetVertexInstanceBinormalSigns()[V] = 1.f;
        At.GetVertexInstanceColors()[V] = FVector4f(1.f, 1.f, 1.f, 1.f);
        At.GetVertexInstanceUVs().Set(V, 0, FVector2f(1.f - .5f * Bright, .5f));
        return V;
    }

    void Spot(const FVector& Middle, const FVector& Wide, const FVector& High, float Bright, int32 Sides, bool bLamps = false)
    {
        const FVector3f Normal(FVector::CrossProduct(Wide, High).GetSafeNormal());
        const FVertexInstanceID Heart = Corner(Middle, Normal, Bright);
        TArray<FVertexInstanceID, TInlineAllocator<8>> Rim;
        for (int32 I = 0; I < Sides; ++I)
        {
            const double Turn = UE_DOUBLE_TWO_PI * I / Sides;
            FVector Edge = Wide * FMath::Cos(Turn) + High * FMath::Sin(Turn);
            if (Middle.Z > 0. && Middle.Z + Edge.Z < 0.) Edge *= Middle.Z / -Edge.Z;        // it has faded where it meets the road; cut off there, it would show a line
            Rim.Add(Corner(Middle + Edge, Normal, 0.f));
        }
        for (int32 I = 0; I < Sides; ++I)
        {
            const FVertexInstanceID Three[3] = {Heart, Rim[I], Rim[(I + 1) % Sides]};
            Description.CreateTriangle(bLamps ? Lamps : Group, TArrayView<const FVertexInstanceID>(Three, 3));
        }
    }

    UStaticMesh* Build(UObject* Outer, UMaterialInterface* Material)
    {
        UStaticMesh* const Mesh = NewObject<UStaticMesh>(Outer, NAME_None, RF_Transient);
        for (int32 Slot = 0; Slot < Description.PolygonGroups().Num(); ++Slot) Mesh->GetStaticMaterials().Add_GetRef(FStaticMaterial(Material, Slot ? TEXT("Lamps") : TEXT("Spray"))).UVChannelData = FMeshUVChannelInfo(100.f);
        UStaticMesh::FBuildMeshDescriptionsParams Params;
        Params.bMarkPackageDirty = false;
        Params.bCommitMeshDescription = false;
        Params.bFastBuild = true;
        Params.bBuildSimpleCollision = false;
        UStaticMesh::FBuildMeshDescriptionsLODParams Level;
        Level.bUseFullPrecisionUVs = true;
        Params.PerLODOverrides.Add(Level);
        Mesh->BuildFromMeshDescriptions({&Description}, Params);
        return Mesh;
    }
};

// Behind every wheel a row of puffs that grow, rise and thin out, and a veil between the two rows behind the car. A puff is two cards that cross, each pair turned another
// way: a card is a bright line to whoever looks along it, and one looks along a car or across it more than any other way.
// By night the veil and the cards across the rows, from the bumper on, are what the tail lamps light.
void Mist(FSpots& Out, bool bNight)
{
    FRandomStream Rng(77);
    if (bNight) Out.AddLamps();
    for (int32 Wheel = 0; Wheel < 4; ++Wheel)
    {
        const bool bFront = Wheel < 2;
        const double Side = Wheel & 1 ? 1. : -1.;
        for (int32 I = 0; I < (bFront ? 3 : 7); ++I)
        {
            FVector At((bFront ? Axle : -Axle) - 30. - 44. * I + Rng.FRandRange(-9.f, 9.f), Side * (Track + 4. * I + Rng.FRandRange(-7.f, 7.f)), 7. + 7.5 * I + Rng.FRandRange(-3.f, 5.f));
            float Bright = FMath::Min((bFront ? .56f : .72f) - .070f * I, bNight ? .50f : 1.f);     // from behind the whole row lies in one place: with the first ones brighter there was a lamp at the wheel
            double High = 17. + 9. * I;
            const double Long = 34. + 14. * I, Wide = 18. + 11. * I, Way = (I + Wheel) & 1 ? 1. : -1.;
            // The front wheels' water keeps under the sills. Higher up the cards went through the doors, and a grey patch with sharp edges blinked there each time the row was turned round.
            if (bNight && bFront) { At.Z = 5.; High = 10. + I; Bright *= .8f; }
            const double One = FMath::DegreesToRadians(Way * (20. + 5. * ((I * 3 + Wheel * 2) % 7))), Two = FMath::DegreesToRadians(-Way * (32. + 5. * ((I * 2 + Wheel * 3 + 4) % 7)));
            Out.Spot(At, FVector(Long * FMath::Cos(One), Long * FMath::Sin(One), 3. * I), FVector(-6., 0., High), Bright, 8);
            Out.Spot(At - FVector(16., 0., 0.), FVector(Wide * FMath::Cos(Two), Wide * FMath::Sin(Two), 0.), FVector(-5., 0., High), Bright * .92f, 8, bNight && !bFront && I > 1 && I < 5);
        }
    }
    for (int32 I = 0; I < 5; ++I) Out.Spot(FVector(-255. - 62. * I, Rng.FRandRange(-12.f, 12.f), 16. + 9. * I), FVector(0., 84. + 15. * I, 0.), FVector(-6., 0., 16. + 10. * I), .44f - .06f * I, 8, bNight);
}

// What a wheel throws to its right, a fifth of a second after it: drops on their arcs, and the thin body of the sheet between them.
void Sheet(FSpots& Out)
{
    FRandomStream Rng(191);
    const auto Arc = [](double Back, double Up, double Fast, double Age, FVector& At, FVector& Way)
    {
        const FVector Start(-FMath::Sin(Back) * FMath::Cos(Up) * Fast, FMath::Cos(Back) * FMath::Cos(Up) * Fast, FMath::Sin(Up) * Fast);
        At = Start * Age - FVector(0., 0., 490. * Age * Age);
        Way = (Start - FVector(0., 0., 980. * Age)).GetSafeNormal();
    };
    FVector At, Way;
    for (int32 I = 0; I < 44; ++I)
    {
        Arc(FMath::DegreesToRadians(Rng.FRandRange(4.f, 66.f)), FMath::DegreesToRadians(Rng.FRandRange(14.f, 56.f)), Rng.FRandRange(260.f, 620.f), Rng.FRandRange(.13f, .30f), At, Way);
        Out.Spot(At, Way * Rng.FRandRange(8.f, 21.f), FVector::CrossProduct(Way, FVector::UpVector).GetSafeNormal() * Rng.FRandRange(1.4f, 2.8f), Rng.FRandRange(.75f, 1.f), 4);
    }
    for (int32 I = 0; I < 12; ++I)
    {
        Arc(FMath::DegreesToRadians(8. + 5. * I), FMath::DegreesToRadians(Rng.FRandRange(20.f, 44.f)), Rng.FRandRange(280.f, 520.f), .21, At, Way);
        const FVector Out2D = FVector(At.X, At.Y, 0.).GetSafeNormal();
        Out.Spot(At, Out2D * Rng.FRandRange(26.f, 44.f), FVector(0., 0., Rng.FRandRange(22.f, 38.f)), .60f, 8);
        Out.Spot(At * .55, Way * Rng.FRandRange(30.f, 48.f), FVector::CrossProduct(Way, Out2D).GetSafeNormal() * Rng.FRandRange(14.f, 24.f), .58f, 8);
    }
}

// What a sole throws up as it comes down in water, a twelfth of a second later: short drops all round, a little longer than wide, over a low ring.
void Crown(FSpots& Out)
{
    FRandomStream Rng(58);
    for (int32 I = 0; I < 24; ++I)
    {
        const double Round = UE_DOUBLE_TWO_PI * (I + Rng.FRandRange(-.4f, .4f)) / 24., Up = FMath::DegreesToRadians(Rng.FRandRange(26.f, 64.f)), Fast = Rng.FRandRange(90.f, 220.f), Age = Rng.FRandRange(.05f, .11f);
        const FVector Start(FMath::Cos(Round) * FMath::Cos(Up) * Fast, FMath::Sin(Round) * FMath::Cos(Up) * Fast * .8, FMath::Sin(Up) * Fast);
        const FVector Way = (Start - FVector(0., 0., 980. * Age)).GetSafeNormal();
        Out.Spot(FVector(FMath::Cos(Round) * 10., FMath::Sin(Round) * 5., 1.5) + Start * Age - FVector(0., 0., 490. * Age * Age), Way * Rng.FRandRange(1.8f, 4.6f),
            FVector::CrossProduct(Way, FVector::UpVector).GetSafeNormal() * Rng.FRandRange(.55f, 1.f), Rng.FRandRange(.75f, 1.f), 4);
    }
    for (int32 I = 0; I < 8; ++I)
    {
        const double Round = UE_DOUBLE_TWO_PI * I / 8.;
        Out.Spot(FVector(FMath::Cos(Round) * 13., FMath::Sin(Round) * 8., 3.), FVector(-FMath::Sin(Round) * 7., FMath::Cos(Round) * 6., 0.), FVector(FMath::Cos(Round) * 2., FMath::Sin(Round) * 2., Rng.FRandRange(3.5f, 6.f)), .55f, 8);
    }
}
}

bool UPalmRoadSpray::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
    return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

namespace PalmSprayShape
{
/** How much of a car stands on the road, 0 to 1. Of one whose wheels nobody knows: all of it. */
float OnRoad(const APalmVehicle& Car)
{
    int32 Known = 0, Down = 0;
    for (int32 I = 0; I < 4; ++I) if (FPalmRideStand Stand; FPalmRide::Stands(Car, I, Stand)) { ++Known; Down += Stand.bDown ? 1 : 0; }
    return Known > 0 ? float(Down) / Known : 1.f;
}
}

UStaticMeshComponent* UPalmRoadSpray::Place(UStaticMesh* Mesh, UMaterialInterface* Material)
{
    UMaterialInstanceDynamic* const Glow = UMaterialInstanceDynamic::Create(Material, this);
    Glow->SetScalarParameterValue(TEXT("Glow"), 0.f);
    UStaticMeshComponent* const Piece = NewObject<UStaticMeshComponent>(Holder, NAME_None, RF_Transient);
    Piece->SetMobility(EComponentMobility::Movable);
    Piece->SetStaticMesh(Mesh);
    Piece->SetMaterial(0, Glow);
    Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Piece->SetGenerateOverlapEvents(false);
    Piece->SetCanEverAffectNavigation(false);
    Piece->SetCastShadow(false);
    Piece->bAffectDistanceFieldLighting = false;
    Piece->bAffectDynamicIndirectLighting = false;
    Piece->SetVisibleInRayTracing(false);
    Piece->TranslucencySortPriority = 4;
    Piece->SetVisibility(false);
    Piece->SetupAttachment(Holder->GetRootComponent());
    Piece->RegisterComponent();
    Glows.Add(Glow);
    Pieces.Add(Piece);
    return Piece;
}

void UPalmRoadSpray::Prepare(UWorld& World)
{
    if (bPrepared) return;
    bPrepared = true;
    UMaterialInterface* const Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/BlastFx/Materials/M_PalmGlow.M_PalmGlow"));
    FActorSpawnParameters Params;
    Params.ObjectFlags |= RF_Transient;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    Holder = Material ? World.SpawnActor<AActor>(Params) : nullptr;
    if (!Holder) return;
    bNight = PalmSprayShape::CVarSprayNight.GetValueOnGameThread() != 0;
    USceneComponent* const Root = NewObject<USceneComponent>(Holder, NAME_None, RF_Transient);
    Holder->SetRootComponent(Root);
    Root->RegisterComponent();
    {
        PalmSprayShape::FSpots Spots;
        PalmSprayShape::Mist(Spots, bNight);
        Shapes.Add(Spots.Build(this, Material));
    }
    {
        PalmSprayShape::FSpots Spots;
        PalmSprayShape::Sheet(Spots);
        Shapes.Add(Spots.Build(this, Material));
    }
    {
        PalmSprayShape::FSpots Spots;
        PalmSprayShape::Crown(Spots);
        Shapes.Add(Spots.Build(this, Material));
    }
    for (int32 I = 0; I < MaxCars + MaxSheets + MaxCrowns; ++I) Place(Shapes[I < MaxCars ? 0 : I < MaxCars + MaxSheets ? 1 : 2], Material);
    Mists.SetNum(MaxCars);
    Sheets.SetNum(MaxSheets + MaxCrowns);
    for (int32 I = 0; I < MaxCars; ++I) Reds.Add_GetRef(UMaterialInstanceDynamic::Create(Material, this))->SetScalarParameterValue(TEXT("Glow"), 0.f);
    if (bNight) for (int32 I = 0; I < MaxCars; ++I) Pieces[I]->SetMaterial(1, Reds[I]);
}

// The switch was turned: the other mist for all.
void UPalmRoadSpray::Dress(bool bLamps)
{
    bNight = bLamps;
    Tinted = -1.f;
    PalmSprayShape::FSpots Spots;
    PalmSprayShape::Mist(Spots, bNight);
    Shapes[0] = Spots.Build(this, Glows[0]->Parent);
    for (int32 I = 0; I < MaxCars; ++I)
    {
        Mists[I].GlowShown = -1.f;
        Pieces[I]->SetStaticMesh(Shapes[0]);
        Pieces[I]->SetMaterial(0, Glows[I]);
        if (bNight) Pieces[I]->SetMaterial(1, Reds[I]);
    }
}

void UPalmRoadSpray::Hide()
{
    if (!bShown) return;
    bShown = bSaid = false;
    for (UStaticMeshComponent* Piece : Pieces) if (Piece) Piece->SetVisibility(false);
    for (FMist& Mist : Mists) Mist = FMist();
    for (FSheet& Sheet : Sheets) Sheet = FSheet();
    for (FFoot& Foot : Feet) Foot = FFoot();
    NextTake = NextSound = 0.f;
}

// The nearest cars and motorcycles that move on a street. Who has a mist keeps it as long as he is one of them.
void UPalmRoadSpray::Take(UWorld& World, const FVector& Camera, bool bSpare)
{
    struct FNear { double Away; APalmVehicle* Car; };
    TArray<FNear, TInlineAllocator<32>> Near;
    for (TActorIterator<APalmVehicle> It(&World); It; ++It)
    {
        const EPalmVehicleKind Kind = It->GetVehicleKind();
        if ((Kind != EPalmVehicleKind::Car && Kind != EPalmVehicleKind::Bike) || It->IsHidden()) continue;
        const FVector At = It->GetActorLocation();
        const double Away = FVector::DistSquared(At, Camera);
        if (Away > FMath::Square(PalmSprayShape::Reach) || FMath::Max(It->GetSpeedKmh() / .036f, FMath::Abs(It->GetSignedSpeed())) < PalmSprayShape::Slowest || At.Z > PalmBeachTraffic::RoadZ() + PalmSprayShape::Flies || !PalmBeachTraffic::OnCarriageway(At.X, At.Y)) continue;
        Near.Add({Away, *It});
    }
    Near.Sort([](const FNear& A, const FNear& B) { return A.Away < B.Away; });
    if (const int32 Most = MaxCars / (bSpare ? 2 : 1); Near.Num() > Most) Near.SetNum(Most);
    for (FMist& Mist : Mists)
    {
        const int32 At = Mist.Car.IsValid() ? Near.IndexOfByPredicate([&Mist](const FNear& Each) { return Each.Car == Mist.Car.Get(); }) : INDEX_NONE;
        Mist.bWanted = At != INDEX_NONE;
        if (Mist.bWanted) Near.RemoveAt(At);
    }
    for (const FNear& Each : Near)
    {
        FMist* const Free = Mists.FindByPredicate([](const FMist& Mist) { return !Mist.bWanted && Mist.Share <= 0.f; });
        if (!Free) break;
        *Free = FMist();
        Free->Car = Each.Car;
        Free->bWanted = true;
        const UBoxComponent* const Hull = Cast<UBoxComponent>(Each.Car->GetRootComponent());
        const FVector Half = Hull ? Hull->GetScaledBoxExtent() : FVector(PalmSprayShape::HalfLong, PalmSprayShape::HalfWide, 50.);
        Free->Half = FVector2D(FMath::Clamp(Half.X, 90., 420.), FMath::Clamp(Half.Y, 30., 130.));
    }
}

void UPalmRoadSpray::Splash(bool bCrown, const FVector& At, float Yaw, float Side, const FVector& Drift, float Strength)
{
    int32 I = bCrown ? MaxSheets : 0;
    const int32 End = bCrown ? Sheets.Num() : MaxSheets;
    while (I < End && Sheets[I].Age >= 0.f) ++I;
    if (I >= End) return;
    FSheet& Place = Sheets[I];
    Place = FSheet();
    Place.At = At;
    Place.Drift = Drift;
    Place.Yaw = Yaw;
    Place.Side = Side;
    Place.Age = 0.f;
    Place.Strength = Strength;
    ++(bCrown ? Steps : Splashes);
}

// The player on foot. A foot that swung through and now stands still has just come down: is there water?
void UPalmRoadSpray::Walk(UWorld& World, const UPalmStreetWater& Water, float DeltaTime)
{
    const APlayerController* const PC = World.GetFirstPlayerController();
    const ACharacter* const Hero = PC ? Cast<ACharacter>(PC->GetPawn()) : nullptr;
    const UCharacterMovementComponent* const Move = Hero ? Hero->GetCharacterMovement() : nullptr;
    if (!Move || !Move->IsMovingOnGround() || !Hero->GetMesh() || Hero->IsHidden() || DeltaTime < .001f) { Feet[0] = Feet[1] = FFoot(); return; }
    static const FName Balls[2] = {TEXT("ball_l"), TEXT("ball_r")};
    const float Speed = float(Hero->GetVelocity().Size2D());
    for (int32 I = 0; I < 2; ++I)
    {
        FFoot& Foot = Feet[I];
        const FVector At = Hero->GetMesh()->GetSocketLocation(Balls[I]);
        const float Fast = float(FVector::Dist2D(At, Foot.Was)) / DeltaTime;
        Foot.Was = At;
        if (Fast > FMath::Max(140.f, .8f * Speed)) { Foot.bSwings = Fast < 3000.f; continue; }      // so far in one frame he was set down somewhere else
        if (!Foot.bSwings || Fast > FMath::Max(50.f, .3f * Speed)) continue;
        Foot.bSwings = false;
        const double High = At.Z - PalmBeachTraffic::RoadZ();
        if (High < -12. || High > 34.) continue;        // on the road or on the walk, not on a roof over it
        const float Cover = Water.CoverAt(At);
        const bool bPool = Cover > .82f;
        if (!bPool && (Cover < .4f || Speed < 330.f)) continue;     // out of a film only a runner beats drops
        Splash(true, FVector(At.X, At.Y, PalmBeachTraffic::RoadZ() + (High > 16. ? 19.5 : .5)), float(Hero->GetActorRotation().Yaw), 1.f, Hero->GetVelocity() * .2, bPool ? FMath::Clamp(.7f + Speed / 900.f, .7f, 1.3f) : .4f);
        if (bPool) UPalmSound::Play(&World, TEXT("footstep_water"), At, FMath::Clamp(.14f + Speed / 3500.f, .16f, .3f), FMath::FRandRange(.94f, 1.08f));
    }
}

void UPalmRoadSpray::Step(UWorld& World, const FVector& Camera, float Wet, float Dark, bool bSpare, float DeltaTime)
{
    const float Much = FMath::Max(PalmSprayShape::CVarSpray.GetValueOnGameThread(), 0.f), Power = Much * FMath::Clamp((Wet - .2f) / .45f, 0.f, 1.f);
    if (Power <= 0.f || Pieces.Num() < MaxCars + MaxSheets + MaxCrowns || !PalmBeachTraffic::Active()) { Hide(); return; }
    bShown = true;
    if (const bool bLamps = PalmSprayShape::CVarSprayNight.GetValueOnGameThread() != 0; bLamps != bNight) Dress(bLamps);
    NextSound -= DeltaTime;
    NextTake -= DeltaTime;
    if (NextTake <= 0.f)
    {
        NextTake = .3f;
        Take(World, Camera, bSpare);
    }
    // As bright as the rain is under the same sky; in the dark most of its light comes from the tail lamps before it.
    const float Light = (Dark < .6f ? FMath::Lerp(.36f, .27f, Dark / .6f) : FMath::Lerp(.27f, bNight ? .125f : .22f, (Dark - .6f) / .4f)) / 6.f;
    if (FMath::Abs(Dark - Tinted) > .05f)
    {
        Tinted = Dark;
        const FLinearColor Water(4.7f, 5.6f, 6.8f), Lit = FMath::Lerp(Water, FLinearColor(5.6f, 4.8f, 5.2f), Dark);
        for (int32 I = 0; I < Glows.Num(); ++I) Glows[I]->SetVectorParameterValue(TEXT("Tint"), I < MaxCars || bNight ? Lit : Water);
        for (UMaterialInstanceDynamic* const Red : Reds) Red->SetVectorParameterValue(TEXT("Tint"), FMath::Lerp(Water, FLinearColor(6.6f, 2.1f, 1.9f), Dark));
    }
    const UPalmStreetWater* const Water = World.GetSubsystem<UPalmStreetWater>();
    const double Ground = PalmBeachTraffic::RoadZ() + .5;
    for (int32 I = 0; I < Mists.Num(); ++I)
    {
        FMist& Mist = Mists[I];
        const APalmVehicle* const Car = Mist.Car.Get();
        if (!Car || Car->IsHidden()) { if (Mist.Share > 0.f || Mist.Car.IsExplicitlyNull() == false) { Mist = FMist(); Pieces[I]->SetVisibility(false); } continue; }
        const FVector At = Car->GetActorLocation(), Forward = Car->GetActorForwardVector();
        const float Speed = FMath::Max(Car->GetSpeedKmh() / .036f, FMath::Abs(Car->GetSignedSpeed())), Yaw = float(Car->GetActorRotation().Yaw);
        const bool bBack = Car->GetSignedSpeed() < -100.f;
        const float Rolls = Mist.bWanted && !bBack && At.Z < Ground + PalmSprayShape::Flies ? FMath::GetMappedRangeValueClamped(FVector2f(PalmSprayShape::Slowest, PalmSprayShape::Full), FVector2f(.12f, 1.f), Speed) : 0.f;
        // Near the camera the mist comes off each tyre by itself (UPalmTyres::Deep) and this one only fills in behind it; further off it is all there is. By the same rule: none from a slow one, none from one in the air.
        const bool bDeep = UPalmTyres::Deep();
        const float Goal = bDeep && Rolls > 0.f ? FPalmTyreDepth::ByPace(Speed * .036f) * PalmSprayShape::OnRoad(*Car) : Rolls;
        Mist.Share = FMath::FInterpConstantTo(Mist.Share, Goal, DeltaTime, Goal > Mist.Share ? 1.6f : 2.5f);
        const FVector2D Way = FVector2D(Forward).GetSafeNormal(), Right(-Way.Y, Way.X);
        Mist.NextLook -= DeltaTime;
        if (Mist.NextLook <= 0.f && Water && Speed > 350.f && Rolls > 0.f)
        {
            Mist.NextLook = .09f;       // under the front wheels: how deep, and has one just run into a pool?
            float Sum = 0.f;
            for (int32 Side = 0; Side < 2; ++Side)
            {
                FPalmRideStand Stand;           // where that wheel is, on whatever car; a motorcycle has it in the middle
                const FVector2D Wheel = Car->GetVehicleKind() == EPalmVehicleKind::Car && FPalmRide::Stands(*Car, Side, Stand) ? FVector2D(Stand.Hub) : FVector2D(At) + Way * (Mist.Half.X * .61) + Right * (Mist.Half.Y * (Side ? .82 : -.82));
                const float Cover = Water->CoverAt(FVector(Wheel.X, Wheel.Y, Ground));
                const bool bIn = Cover > .93f;
                const bool bHits = !Mist.bIn[Side];
                Mist.NextSheet[Side] -= .09f;
                if (bIn && !bBack && (bHits || (Mist.NextSheet[Side] <= 0.f && Speed > 420.f)))     // it runs into one, or goes on along a full gutter
                {
                    Mist.NextSheet[Side] = .17f;
                    const FVector Hit(Wheel.X, Wheel.Y, Ground);
                    const float Strength = FMath::Clamp((Speed - 200.f) / 900.f, .25f, 1.f) * (bHits ? 1.f : .75f);
                    if (!UPalmTyres::Throws()) Splash(false, Hit, Yaw, Side ? 1.f : -1.f, FVector(Way.X, Way.Y, 0.) * Speed * .35, Strength);
                    if (NextSound <= 0.f && FVector::DistSquared(Hit, Camera) < FMath::Square(3000.))
                    {
                        NextSound = bHits ? .22f : .5f;     // both wheels of an axle, and two cars side by side, are one splash
                        UPalmSound::Play(&World, TEXT("impact_water"), Hit, UPalmTyres::Throws() ? .14f + .38f * Strength : .10f + .28f * Strength, FMath::FRandRange(.68f, .86f));
                    }
                }
                Mist.bIn[Side] = bIn;
                Sum += Cover * .5f;
            }
            Mist.Cover = Sum;
        }
        const double Room = FVector::Dist(Camera, FVector(At.X - Way.X * 340., At.Y - Way.Y * 340., Ground + 60.));       // his own car's must not hang before the camera behind it
        const float Near = FMath::Min(.83f, .45f / FMath::Max(Mist.Share, .01f));      // as bright as beside the old water from some sixty km/h up, and less below
        const float Drawn = !UPalmTyres::Throws() ? 1.6f : bDeep ? FMath::Lerp(Near, 1.3f, float(FMath::SmoothStep(UPalmTyres::Thins, UPalmTyres::Gone, FVector::Dist(Camera, At)))) : .45f;
        const float Glow = Light * Power * Drawn * Mist.Share * (.45f + .75f * Mist.Cover) * float(FMath::Clamp((Room - 90.) / 330., .15, 1.));
        Pieces[I]->SetVisibility(Glow > .0008f);
        if (Glow <= .0008f)
        {
            if (!Mist.bWanted) Mist = FMist();
            continue;
        }
        if (FMath::Abs(Glow - Mist.GlowShown) > .04f * FMath::Max(Mist.GlowShown, 0.f))
        {
            Mist.GlowShown = Glow;
            Glows[I]->SetScalarParameterValue(TEXT("Glow"), Glow);
            if (bNight) Reds[I]->SetScalarParameterValue(TEXT("Glow"), Glow);
        }
        Mist.NextShape -= DeltaTime;
        if (Mist.NextShape <= 0.f)
        {
            Mist.NextShape = .07f;      // never twice the same: the other way round, a little on, a little higher
            Mist.bMirror = !Mist.bMirror;
            Mist.Along = FMath::FRandRange(-16.f, 10.f);
            Mist.High = FMath::FRandRange(.82f, 1.2f);
        }
        const FVector Middle(At.X + Way.X * Mist.Along, At.Y + Way.Y * Mist.Along, Ground);
        Pieces[I]->SetWorldTransform(FTransform(FRotator(0., Yaw, 0.), Middle,
            FVector(Mist.Half.X / PalmSprayShape::HalfLong, Mist.Half.Y / PalmSprayShape::HalfWide * (Mist.bMirror ? -1. : 1.), Mist.High * (.75f + .45f * Mist.Share))));
    }
    if (Water) Walk(World, *Water, DeltaTime);
    const float Thrown = Light * 2.3f * Much * FMath::Clamp((Wet - .2f) / .1f, 0.f, 1.f);     // the mist thins with the film; a pool splashes as long as it is there
    int32 Flying = 0;
    for (int32 I = 0; I < Sheets.Num(); ++I)
    {
        FSheet& Sheet = Sheets[I];
        if (Sheet.Age < 0.f) continue;
        Sheet.Age += DeltaTime;
        UStaticMeshComponent* const Piece = Pieces[MaxCars + I];
        const float Life = I < MaxSheets ? PalmSprayShape::SheetLife : PalmSprayShape::CrownLife;
        if (Sheet.Age >= Life) { Sheet.Age = -1.f; Piece->SetVisibility(false); continue; }
        ++Flying;
        const float Part = Sheet.Age / Life, Open = .35f + .85f * FMath::Sqrt(Part), Big = .7f + .5f * Sheet.Strength;
        Sheet.At += Sheet.Drift * DeltaTime;
        Piece->SetWorldTransform(FTransform(FRotator(0., Sheet.Yaw, 0.), Sheet.At, FVector(Open * Big, Open * Big * Sheet.Side, Big * Open * (1.25f - .55f * Part))));
        Glows[MaxCars + I]->SetScalarParameterValue(TEXT("Glow"), Thrown * Sheet.Strength * FMath::Pow(1.f - Part, 1.3f) * FMath::Min(1.f, Part * 8.f + .2f));
        Piece->SetVisibility(true);
    }
    if (!bSaid && Flying > 0)
    {
        bSaid = true;
        UE_LOG(LogTemp, Display, TEXT("PALM_SPRAY first splash %s"), *Status());
    }
}

FString UPalmRoadSpray::Status() const
{
    int32 Now = 0;
    for (const FMist& Mist : Mists) Now += Mist.Share > 0.f ? 1 : 0;
    return FString::Printf(TEXT("mists=%d splashes=%d steps=%d night=%d"), Now, Splashes, Steps, int32(bNight));
}
