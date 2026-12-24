#include "PalmRoadSpray.h"
#include "PalmMapBeachTraffic.h"
#include "PalmStreetWater.h"
#include "PalmVehicle.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"

namespace PalmSprayShape
{
TAutoConsoleVariable<float> CVarSpray(TEXT("palm.Weather.Spray"), 1.f,
    TEXT("The mist and the sheets of water that wheels throw up on a wet street: how strong; 0 = none, as before."), ECVF_Default);

constexpr double Reach = 6500.;
constexpr float HalfLong = 230.f, HalfWide = 90.f, Axle = 140.f, Track = 74.f;      // of the car the mist is made for; for the others it is stretched
constexpr float SheetLife = .42f;
constexpr float Slowest = 260.f, Full = 1100.f;             // cm/s: the traffic of the town goes six metres a second, and that must be seen already
constexpr double Flies = 260.;                              // so high over the road a car has left it

// Soft spots of light in one mesh. The material makes a round spot of the texture coordinates, bright in the middle of the picture: a corner says with them how bright it is.
struct FSpots
{
    FMeshDescription Description;
    FPolygonGroupID Group;

    FSpots()
    {
        FStaticMeshAttributes At(Description);
        At.Register();
        At.GetVertexInstanceUVs().SetNumChannels(1);
        Group = Description.CreatePolygonGroup();
        At.GetPolygonGroupMaterialSlotNames()[Group] = TEXT("Spray");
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

    void Spot(const FVector& Middle, const FVector& Wide, const FVector& High, float Bright, int32 Sides)
    {
        const FVector3f Normal(FVector::CrossProduct(Wide, High).GetSafeNormal());
        const FVertexInstanceID Heart = Corner(Middle, Normal, Bright);
        TArray<FVertexInstanceID, TInlineAllocator<8>> Rim;
        for (int32 I = 0; I < Sides; ++I)
        {
            const double Turn = UE_DOUBLE_TWO_PI * I / Sides;
            Rim.Add(Corner(Middle + Wide * FMath::Cos(Turn) + High * FMath::Sin(Turn), Normal, 0.f));
        }
        for (int32 I = 0; I < Sides; ++I)
        {
            const FVertexInstanceID Three[3] = {Heart, Rim[I], Rim[(I + 1) % Sides]};
            Description.CreateTriangle(Group, TArrayView<const FVertexInstanceID>(Three, 3));
        }
    }

    UStaticMesh* Build(UObject* Outer, UMaterialInterface* Material)
    {
        UStaticMesh* const Mesh = NewObject<UStaticMesh>(Outer, NAME_None, RF_Transient);
        Mesh->GetStaticMaterials().Add_GetRef(FStaticMaterial(Material, TEXT("Spray"))).UVChannelData = FMeshUVChannelInfo(100.f);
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

// Behind every wheel a row of puffs that grow, rise and thin out, some to be seen from the side and some from behind, and a veil between the two rows behind the car.
void Mist(FSpots& Out)
{
    FRandomStream Rng(77);
    for (int32 Wheel = 0; Wheel < 4; ++Wheel)
    {
        const bool bFront = Wheel < 2;
        const double Side = Wheel & 1 ? 1. : -1.;
        for (int32 I = 0; I < (bFront ? 3 : 7); ++I)
        {
            const FVector At((bFront ? Axle : -Axle) - 30. - 44. * I + Rng.FRandRange(-9.f, 9.f), Side * (Track + 4. * I + Rng.FRandRange(-7.f, 7.f)), 7. + 7.5 * I + Rng.FRandRange(-3.f, 5.f));
            const float Bright = (bFront ? .56f : .72f) - .070f * I;
            const double High = 17. + 9. * I;
            Out.Spot(At, FVector(34. + 14. * I, 0., 3. * I), FVector(-6., 0., High), Bright, 8);
            Out.Spot(At - FVector(16., 0., 0.), FVector(0., 18. + 11. * I, 0.), FVector(-5., 0., High), Bright * .92f, 8);
        }
    }
    for (int32 I = 0; I < 5; ++I) Out.Spot(FVector(-255. - 62. * I, Rng.FRandRange(-12.f, 12.f), 16. + 9. * I), FVector(0., 84. + 15. * I, 0.), FVector(-6., 0., 16. + 10. * I), .44f - .06f * I, 8);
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
}

bool UPalmRoadSpray::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
    return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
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
    USceneComponent* const Root = NewObject<USceneComponent>(Holder, NAME_None, RF_Transient);
    Holder->SetRootComponent(Root);
    Root->RegisterComponent();
    {
        PalmSprayShape::FSpots Spots;
        PalmSprayShape::Mist(Spots);
        Shapes.Add(Spots.Build(this, Material));
    }
    {
        PalmSprayShape::FSpots Spots;
        PalmSprayShape::Sheet(Spots);
        Shapes.Add(Spots.Build(this, Material));
    }
    for (int32 I = 0; I < MaxCars + MaxSheets; ++I) Place(Shapes[I < MaxCars ? 0 : 1], Material);
    Mists.SetNum(MaxCars);
    Sheets.SetNum(MaxSheets);
}

void UPalmRoadSpray::Hide()
{
    if (!bShown) return;
    bShown = bSaid = false;
    for (UStaticMeshComponent* Piece : Pieces) if (Piece) Piece->SetVisibility(false);
    for (FMist& Mist : Mists) Mist = FMist();
    for (FSheet& Sheet : Sheets) Sheet = FSheet();
    NextTake = 0.f;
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

void UPalmRoadSpray::Splash(const FMist& Mist, const FVector& At, float Yaw, float Side, const FVector& Velocity, float Strength)
{
    FSheet* Place = nullptr;
    for (FSheet& Sheet : Sheets) if (Sheet.Age < 0.f) { Place = &Sheet; break; }
    if (!Place) return;
    *Place = FSheet();
    Place->At = At;
    Place->Drift = Velocity * .35;
    Place->Yaw = Yaw;
    Place->Side = Side;
    Place->Age = 0.f;
    Place->Strength = Strength;
    ++Splashes;
}

void UPalmRoadSpray::Step(UWorld& World, const FVector& Camera, float Wet, float Dark, bool bSpare, float DeltaTime)
{
    const float Power = FMath::Max(PalmSprayShape::CVarSpray.GetValueOnGameThread(), 0.f) * FMath::Clamp((Wet - .2f) / .45f, 0.f, 1.f);
    if (Power <= 0.f || Pieces.Num() < MaxCars + MaxSheets || !PalmBeachTraffic::Active()) { Hide(); return; }
    bShown = true;
    NextTake -= DeltaTime;
    if (NextTake <= 0.f)
    {
        NextTake = .3f;
        Take(World, Camera, bSpare);
    }
    // As bright as the rain is under the same sky; in the dark most of its light comes from the tail lamps before it.
    const float Light = (Dark < .6f ? FMath::Lerp(.36f, .27f, Dark / .6f) : FMath::Lerp(.27f, .22f, (Dark - .6f) / .4f)) / 6.f * Power;
    if (FMath::Abs(Dark - Tinted) > .05f)
    {
        Tinted = Dark;
        const FLinearColor Water(4.7f, 5.6f, 6.8f), Lit = FMath::Lerp(Water, FLinearColor(5.6f, 4.8f, 5.2f), Dark);
        for (int32 I = 0; I < Glows.Num(); ++I) Glows[I]->SetVectorParameterValue(TEXT("Tint"), I < MaxCars ? Lit : Water);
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
        const float Goal = Mist.bWanted && !bBack && At.Z < Ground + PalmSprayShape::Flies ? FMath::GetMappedRangeValueClamped(FVector2f(PalmSprayShape::Slowest, PalmSprayShape::Full), FVector2f(.12f, 1.f), Speed) : 0.f;
        Mist.Share = FMath::FInterpConstantTo(Mist.Share, Goal, DeltaTime, Goal > Mist.Share ? 1.6f : 2.5f);
        const FVector2D Way = FVector2D(Forward).GetSafeNormal(), Right(-Way.Y, Way.X);
        Mist.NextLook -= DeltaTime;
        if (Mist.NextLook <= 0.f && Water && Speed > 350.f && Goal > 0.f)
        {
            Mist.NextLook = .09f;       // under the front wheels: how deep, and has one just run into a pool?
            float Sum = 0.f;
            for (int32 Side = 0; Side < 2; ++Side)
            {
                const FVector2D Wheel = FVector2D(At) + Way * (Mist.Half.X * .61) + Right * (Mist.Half.Y * (Side ? .82 : -.82));
                const float Cover = Water->CoverAt(FVector(Wheel.X, Wheel.Y, Ground));
                const bool bIn = Cover > .93f;
                if (bIn && !Mist.bIn[Side] && !bBack) Splash(Mist, FVector(Wheel.X, Wheel.Y, Ground), Yaw, Side ? 1.f : -1.f, FVector(Way.X, Way.Y, 0.) * Speed, FMath::Clamp((Speed - 200.f) / 900.f, .25f, 1.f));
                Mist.bIn[Side] = bIn;
                Sum += Cover * .5f;
            }
            Mist.Cover = Sum;
        }
        const double Room = FVector::Dist(Camera, FVector(At.X - Way.X * 340., At.Y - Way.Y * 340., Ground + 60.));       // his own car's must not hang before the camera behind it
        const float Glow = Light * 1.9f * Mist.Share * (.45f + .75f * Mist.Cover) * float(FMath::Clamp((Room - 90.) / 330., .15, 1.));
        Pieces[I]->SetVisibility(Glow > .0008f);
        if (Glow <= .0008f)
        {
            if (!Mist.bWanted) Mist = FMist();
            continue;
        }
        if (FMath::Abs(Glow - Mist.GlowShown) > .04f * FMath::Max(Mist.GlowShown, 0.f)) { Mist.GlowShown = Glow; Glows[I]->SetScalarParameterValue(TEXT("Glow"), Glow); }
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
    int32 Flying = 0;
    for (int32 I = 0; I < Sheets.Num(); ++I)
    {
        FSheet& Sheet = Sheets[I];
        if (Sheet.Age < 0.f) continue;
        Sheet.Age += DeltaTime;
        UStaticMeshComponent* const Piece = Pieces[MaxCars + I];
        if (Sheet.Age >= PalmSprayShape::SheetLife) { Sheet.Age = -1.f; Piece->SetVisibility(false); continue; }
        ++Flying;
        const float Part = Sheet.Age / PalmSprayShape::SheetLife, Open = .35f + .85f * FMath::Sqrt(Part), Big = .7f + .5f * Sheet.Strength;
        Sheet.At += Sheet.Drift * DeltaTime;
        Piece->SetWorldTransform(FTransform(FRotator(0., Sheet.Yaw, 0.), Sheet.At, FVector(Open * Big, Open * Big * Sheet.Side, Big * Open * (1.25f - .55f * Part))));
        Glows[MaxCars + I]->SetScalarParameterValue(TEXT("Glow"), Light * 2.3f * Sheet.Strength * FMath::Pow(1.f - Part, 1.3f) * FMath::Min(1.f, Part * 8.f + .2f));
        Piece->SetVisibility(true);
    }
    if (!bSaid && Flying > 0)
    {
        bSaid = true;
        UE_LOG(LogTemp, Display, TEXT("PALM_SPRAY first sheet %s"), *Status());
    }
}

FString UPalmRoadSpray::Status() const
{
    int32 Now = 0;
    for (const FMist& Mist : Mists) Now += Mist.Share > 0.f ? 1 : 0;
    return FString::Printf(TEXT("mists=%d splashes=%d"), Now, Splashes);
}
