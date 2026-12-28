#include "PalmWetGlow.h"
#include "PalmCityState.h"
#include "PalmMapBeachCarLamps.h"
#include "PalmMapBeachLook.h"
#include "PalmMapBeachTraffic.h"
#include "PalmPoliceWash.h"
#include "PalmStreetWater.h"
#include "PalmTiny.h"
#include "PalmVehicle.h"
#include "PalmViews.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/LocalLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"

namespace
{
TAutoConsoleVariable<float> CVarWetGlow(TEXT("palm.Weather.WetGlow"), 1.f,
    TEXT("The streaks of light that lamps draw on a wet road in the dark: how strong; 0 = none."), ECVF_Default);
TAutoConsoleVariable<int32> CVarWetGlowLong(TEXT("palm.Weather.WetGlow.Long"), 1,
    TEXT("1 = the streaks begin and end where wet ground still throws the lamp at the eye: narrow, long, broken, and the lamps in sight come first. 0 = soft ovals, as before."), ECVF_Default);
TAutoConsoleVariable<int32> CVarWetGlowReal(TEXT("palm.Weather.WetGlow.Real"), 1,
    TEXT("1 = every point of a streak asks the small slopes of the road whether they show the lamp: it breaks into thin dashes that stay on the road. 0 = the shape is fixed and slides along."), ECVF_Default);
TAutoConsoleVariable<int32> CVarWetGlowFar(TEXT("palm.Weather.WetGlow.Far"), 1,
    TEXT("1 = through a long lens the lamps down the street have their streaks, too, those in the picture first. 0 = up to sixty metres a car's and ninety a street lamp's, whatever the lens."), ECVF_Default);
TAutoConsoleVariable<int32> CVarWetGlowSigns(TEXT("palm.Weather.WetGlow.Signs"), 1,
    TEXT("1 = the neon signs over a street draw their colours on it when it is wet, with some of the streaks of the street lamps, so that there are no more of them than before. 0 = lamps alone, as before."), ECVF_Default);
TAutoConsoleVariable<int32> CVarWetGlowDusk(TEXT("palm.Weather.WetGlow.Dusk"), 1,
    TEXT("1 = the streaks are there as soon as the sun has set, when the road is dark between what it mirrors of the sky. 0 = they come up with the night, as before."), ECVF_Default);
TAutoConsoleVariable<int32> CVarWetGlowRest(TEXT("palm.Weather.WetGlow.Rest"), 1,
    TEXT("1 = a streak that lies behind the camera follows him in every eighth frame only. 0 = in every one, as before."), ECVF_Default);

constexpr double Reach = 6000., LongReach = 9000.;      // from the camera; the lamps of cars are told of up to the first only
constexpr double Lift = 3.;             // above the ground: roads are not as flat as the streak
constexpr double Soaked = .19, Moist = .34;             // how much of a slope the wet ground still has, twice over
constexpr float SlopeSoaked = .082f, SlopeMoist = .115f;    // the same for the material that asks at every point, once, and as a mean

constexpr double SignPiece = 230., SignHigh = 950.;     // so long a piece of a sign is one streak; higher up over the street than this there is none, it would lie at the camera's feet
constexpr int32 SignMost = 10;
struct FPalmSignSpot
{
    uint32 Id = 0;
    TWeakObjectPtr<const USceneComponent> Part;
    FVector At = FVector::ZeroVector, Face = FVector::ZeroVector;
    FLinearColor Tint = FLinearColor::White;
};
TArray<FPalmSignSpot> SignSpots;

// A place on the way from the lamp (0) to the eye (1) throws the light at the eye if the ground there is tilted by half of Lamp/(T*Away) - Eye/((1-T)*Away).
// This is where that comes to Tilt; with a minus the other end of the streak. All in the same units, Tilt times Away.
double StreakEnd(double Lamp, double Eye, double Tilt)
{
    const double B = Tilt + Lamp + Eye;
    return (B - FMath::Sqrt(FMath::Max(B * B - 4. * Tilt * Lamp, 0.))) / (2. * Tilt);
}

float Hills(float X, uint32 Seed)
{
    const auto Peak = [Seed](int32 I) { uint32 H = uint32(I) * 374761393u + Seed * 668265263u; H = (H ^ (H >> 13)) * 1274126177u; return float((H ^ (H >> 16)) & 0xffffu) / 32767.5f - 1.f; };
    const int32 At = FMath::FloorToInt32(X);
    return FMath::Lerp(Peak(At), Peak(At + 1), FMath::SmoothStep(0.f, 1.f, X - At));
}
}

bool UPalmWetGlow::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
    return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

// One streak, a metre long and a metre wide at the mirror image, the lamp at its -X. The material makes a round spot of the texture coordinates;
// here every corner takes the brightness it needs from that, so the streak can fray and break without a picture of its own.
UStaticMesh* UPalmWetGlow::Streak(UMaterialInterface* Material, double Lamp, uint32 Seed)
{
    constexpr int32 Rows = 110, Across = 7;
    static constexpr float Sides[Across] = {-1.f, -.62f, -.28f, 0.f, .28f, .62f, 1.f}, Fades[Across] = {0.f, .20f, .66f, 1.f, .66f, .20f, 0.f};
    constexpr double Eye = 150., Away = 2800.;
    const double From = StreakEnd(Lamp, Eye, Soaked * Away), To = StreakEnd(Lamp, Eye, -Soaked * Away), Image = Lamp / (Lamp + Eye);
    FMeshDescription Description;
    FStaticMeshAttributes At(Description);
    At.Register();
    At.GetVertexInstanceUVs().SetNumChannels(1);
    auto Places = At.GetVertexPositions();
    auto Normals = At.GetVertexInstanceNormals();
    auto Tangents = At.GetVertexInstanceTangents();
    auto Signs = At.GetVertexInstanceBinormalSigns();
    auto Colours = At.GetVertexInstanceColors();
    auto Uvs = At.GetVertexInstanceUVs();
    const FPolygonGroupID Group = Description.CreatePolygonGroup();
    At.GetPolygonGroupMaterialSlotNames()[Group] = TEXT("Streak");
    TArray<FVertexInstanceID> Corners;
    for (int32 Row = 0; Row < Rows; ++Row)
    {
        const float U = float(Row) / (Rows - 1);
        const double T = FMath::Lerp(From, To, double(U));
        const double Tilt = (Lamp / (T * Away) - Eye / ((1. - T) * Away)) / Soaked;
        const float Lit = FMath::Max((FMath::Exp(-2.6f * float(Tilt * Tilt)) - .075f) / .925f, 0.f) * FMath::Clamp(.92f + .38f * Hills(U * 7.f, Seed), .3f, 1.3f);
        const float Wide = float((Lamp * (1. - T) + Eye * T) / (Lamp * (1. - Image) + Eye * Image)), Aside = .10f * Hills(U * 17.f, Seed + 3);
        for (int32 K = 0; K < Across; ++K)
        {
            // Every line along it frays and breaks for itself; were they to do it together, it would look turned on a lathe.
            const float Broken = FMath::Clamp(.76f + .55f * Hills(U * 34.f, Seed + 20 + K) + .28f * Hills(U * 15.f, Seed + 30 + K / 3), .06f, 1.35f);
            const FVertexID Vertex = Description.CreateVertex();
            Places[Vertex] = FVector3f(100.f * (U - .5f), 50.f * (Wide * Sides[K] * (1.f + .20f * Hills(U * 30.f, Seed + 10 + K)) + Aside), 0.f);
            const FVertexInstanceID V = Description.CreateVertexInstance(Vertex);
            Normals[V] = FVector3f(0.f, 0.f, 1.f);
            Tangents[V] = FVector3f(1.f, 0.f, 0.f);
            Signs[V] = 1.f;
            Colours[V] = FVector4f(1.f, 1.f, 1.f, 1.f);
            Uvs.Set(V, 0, FVector2f(1.f - .5f * FMath::Pow(FMath::Clamp(Lit * Fades[K] * Broken, 0.f, 1.f), 1.f / 2.2f), .5f));
            Corners.Add(V);
        }
    }
    for (int32 Row = 0; Row + 1 < Rows; ++Row)
        for (int32 K = 0; K + 1 < Across; ++K)
        {
            const FVertexInstanceID A = Corners[Row * Across + K], B = Corners[Row * Across + K + 1], C = Corners[(Row + 1) * Across + K + 1], D = Corners[(Row + 1) * Across + K];
            const FVertexInstanceID One[3] = {A, B, C}, Two[3] = {A, C, D};
            Description.CreateTriangle(Group, TArrayView<const FVertexInstanceID>(One, 3));
            Description.CreateTriangle(Group, TArrayView<const FVertexInstanceID>(Two, 3));
        }
    UStaticMesh* const Mesh = NewObject<UStaticMesh>(this, NAME_None, RF_Transient);
    Mesh->GetStaticMaterials().Add_GetRef(FStaticMaterial(Material, TEXT("Streak"))).UVChannelData = FMeshUVChannelInfo(100.f);
    UStaticMesh::FBuildMeshDescriptionsParams Build;
    Build.bMarkPackageDirty = false;
    Build.bCommitMeshDescription = false;
    Build.bFastBuild = true;
    Build.bBuildSimpleCollision = false;
    UStaticMesh::FBuildMeshDescriptionsLODParams Level;
    Level.bUseFullPrecisionUVs = true;
    Build.PerLODOverrides.Add(Level);
    Mesh->BuildFromMeshDescriptions({&Description}, Build);
    return Mesh;
}

// Two shapes for lamps on posts and two for those of cars, so that neighbours are not alike; or the old oval.
void UPalmWetGlow::Dress(bool bNow, bool bAsk)
{
    bLong = bNow;
    bReal = bAsk;
    for (int32 I = 0; I < Cards.Num(); ++I)
    {
        UStaticMesh* const Shape = bReal ? Sheet.Get() : Shapes[bLong && Shapes.Num() == 5 ? (I < ForCars ? 1 : 3) + (I & 1) : 0].Get();
        Cards[I]->SetStaticMesh(Shape);
        Cards[I]->SetMaterial(0, bReal ? Waters[I] : Glows[I]);
        Streaks[I].SizeShown = FVector2D::ZeroVector;
        Streaks[I].GlowShown = -1.f;
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_WETGLOW long=%d cards=%d real=%d skin=%s"), bLong ? 1 : 0, Cards.Num(), bReal ? 1 : 0, Waters.Num() ? TEXT("new") : TEXT("old"));
}

void UPalmWetGlow::Prepare(UWorld& World)
{
    if (bPrepared) return;
    bPrepared = true;
    UStaticMesh* const Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
    UMaterialInterface* const Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/BlastFx/Materials/M_PalmGlow.M_PalmGlow"));
    FActorSpawnParameters Params;
    Params.ObjectFlags |= RF_Transient;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    Holder = Plane && Material ? World.SpawnActor<AActor>(Params) : nullptr;
    if (!Holder) return;
    USceneComponent* Root = NewObject<USceneComponent>(Holder, NAME_None, RF_Transient);
    Holder->SetRootComponent(Root);
    Root->RegisterComponent();
    for (int32 I = 0; I < ForCars + ForLamps; ++I)
    {
        UMaterialInstanceDynamic* Glow = UMaterialInstanceDynamic::Create(Material, this);
        UStaticMeshComponent* Card = NewObject<UStaticMeshComponent>(Holder, NAME_None, RF_Transient);
        Card->SetMobility(EComponentMobility::Movable);
        Card->SetStaticMesh(Plane);
        Card->SetMaterial(0, Glow);
        Card->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Card->SetGenerateOverlapEvents(false);
        Card->SetCanEverAffectNavigation(false);
        Card->SetCastShadow(false);
        Card->bAffectDistanceFieldLighting = false;
        Card->bAffectDynamicIndirectLighting = false;
        Card->SetVisibleInRayTracing(false);
        Card->TranslucencySortPriority = 3;
        Card->SetVisibility(false);
        Card->SetupAttachment(Root);
        Card->RegisterComponent();
        Cards.Add(Card);
        Glows.Add(Glow);
    }
    if (UMaterialInterface* const Water = Cast<UMaterialInterface>(StaticLoadObject(UMaterialInterface::StaticClass(), nullptr, TEXT("/Game/PalmDetail/M_PalmStreak.M_PalmStreak"), nullptr, LOAD_NoWarn | LOAD_Quiet)))
    {
        // A metre from the lamp's foot towards the eye, a metre wide.
        FPalmTiny Flat;
        Flat.Quad(FVector(0., -50., 0.), FVector(100., -50., 0.), FVector(100., 50., 0.), FVector(0., 50., 0.), 0);
        Sheet = Flat.Make(this, {Water}, false);
        for (int32 I = 0; Sheet && I < Cards.Num(); ++I) Waters.Add(UMaterialInstanceDynamic::Create(Water, this));
    }
    Streaks.SetNum(ForCars + ForLamps);
    Shapes = {Plane, Streak(Material, 65., 11), Streak(Material, 65., 47), Streak(Material, 750., 83), Streak(Material, 750., 131)};
    Dress(CVarWetGlowLong.GetValueOnGameThread() != 0, WantsReal());
}

bool UPalmWetGlow::WantsReal() const { return Waters.Num() > 0 && CVarWetGlowLong.GetValueOnGameThread() != 0 && CVarWetGlowReal.GetValueOnGameThread() != 0; }

// From the lamp's foot to where the ground would have to lean three times as much as it mostly does; as wide as that is across, at the higher of lamp and eye.
// The corner of the sheet that is farthest ahead decides, and a metre is to spare for a camera that is a frame ahead of this.
bool UPalmWetGlow::Behind(const FVector& Foot, double Yaw, const FVector2D& Size) const
{
    const FVector Way = FRotator(0., Yaw, 0.).Vector(), Side(-Way.Y, Way.X, 0.);
    return ((Foot - EyeAt[0]) | EyeAhead[0]) + FMath::Max((Way | EyeAhead[0]) * Size.X, 0.) + FMath::Abs(Side | EyeAhead[0]) * Size.Y * .5 < -100.;
}

void UPalmWetGlow::Lay(int32 I, FStreak& S, const FVector& Camera, double Away, double Yaw, float Wet)
{
    const float Slope = FMath::Lerp(SlopeMoist, SlopeSoaked, Wet) * S.Wide, High = float(S.At.Z - S.FloorZ - Lift);
    if (FMath::Abs(Slope - S.SlopeShown) > .003f) { S.SlopeShown = Slope; Waters[I]->SetScalarParameterValue(TEXT("Slope"), Slope); }
    if (FMath::Abs(High - S.HighShown) > 2.f || S.SizeShown.IsZero()) { S.HighShown = High; Waters[I]->SetScalarParameterValue(TEXT("High"), FMath::Max(High, 1.f)); }
    const double Lamp = FMath::Max(double(High), 1.), Eye = FMath::Max(Camera.Z - S.FloorZ, 1.), Steep = (Lamp + Eye) / FMath::Max(Away, 1.);
    const FVector Foot(S.At.X, S.At.Y, S.FloorZ + Lift);
    const FVector2D Size(FMath::Max(StreakEnd(Lamp, Eye, -FMath::Max(6. * Slope * Away * FMath::Min(1. + Steep * Steep, 3.), 1.)) * Away, 60.), FMath::Clamp(6.4 * Slope * FMath::Max(Lamp, Eye) + 24., 60., 800.));
    if (FVector::DistSquared(Foot, S.PlaceShown) < 1. && FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw, S.YawShown)) < .1 && FMath::Abs(Size.X - S.SizeShown.X) < 4. && FMath::Abs(Size.Y - S.SizeShown.Y) < 2.) return;
    // Behind the camera, where it lies and where it should lie, it follows him in every eighth frame only.
    if (bRests && EyesNow == 1 && !S.SizeShown.IsZero() && ((Ticks + I) & 7u) != 0u && Behind(Foot, Yaw, Size) && Behind(S.PlaceShown, S.YawShown, S.SizeShown)) { ++Left; return; }
    ++Laid;
    S.PlaceShown = Foot;
    S.YawShown = Yaw;
    S.SizeShown = Size;
    Cards[I]->SetWorldTransform(FTransform(FRotator(0., Yaw, 0.), Foot, FVector(Size.X / 100., Size.Y / 100., 1.)));
}

void UPalmWetGlow::Hide()
{
    if (!bShown) return;
    bShown = false;
    for (UStaticMeshComponent* Card : Cards) if (Card) Card->SetVisibility(false);
    for (FStreak& S : Streaks) S = FStreak();
    Found.Reset();
    LampAt = 0;
    bSaid = bSaidSigns = false;
    Time = 0.f;
}

void UPalmWetGlow::Sign(const USceneComponent* Part, const FVector& Middle, const FVector& Face, const FVector& Along, double Half, const FLinearColor& Colour)
{
    static uint32 Last = 0;
    if (!Part || Colour.GetMax() <= 0.f) return;
    const int32 Pieces = FMath::Clamp(FMath::RoundToInt32(2. * Half / SignPiece), 1, 4);
    for (int32 I = 0; I < Pieces; ++I)
        SignSpots.Add({++Last, Part, Middle + Along.GetSafeNormal() * (Half * (2. * (I + .5) / Pieces - 1.)), Face, Colour / Colour.GetMax()});
}

// The nearest pieces of signs whose letters one can read from here. They go before the lamps, for a lamp post is a small light and letters are a wide one.
void UPalmWetGlow::TakeSigns(const UWorld& World, const FVector& Camera, const FVector& Ahead)
{
    if (!bReal || CVarWetGlowSigns.GetValueOnGameThread() == 0) return;
    const double Street = PalmBeachTraffic::RoadZ();
    TArray<FNear, TInlineAllocator<64>> Signs;
    for (int32 I = SignSpots.Num() - 1; I >= 0; --I)
    {
        const FPalmSignSpot& Spot = SignSpots[I];
        const USceneComponent* const Part = Spot.Part.Get();
        if (!Part) { SignSpots.RemoveAtSwap(I); continue; }
        const FVector To = Spot.At - Camera;
        const double Away = To.SizeSquared();
        if (Part->GetWorld() != &World || !Part->IsVisible() || Away > FMath::Square(LongReach * Zoom) || (To | Spot.Face) > 0. || Spot.At.Z - Street > SignHigh || Spot.At.Z - Street < 150.) continue;
        const bool bAside = (To | Ahead) < -200. || (To | Ahead) < To.Size() * Within * .8;
        Signs.Add({(bAside ? 4. : 1.) * Away, nullptr, Spot.Id});
    }
    Signs.Sort([](const FNear& A, const FNear& B) { return A.Away < B.Away; });
    for (int32 I = 0; I < FMath::Min(Signs.Num(), bSpare || EyesNow > 1 ? SignMost / 2 : SignMost); ++I) Found.Add({Signs[I].Away * .05, nullptr, Signs[I].Sign});
}

// Where a flat mirror would show the lamp: as far along the way to the camera as the lamp's height is of both heights.
FVector UPalmWetGlow::Mirror(const FStreak& S, const FVector& Camera, double& Away)
{
    const FVector To(Camera.X - S.At.X, Camera.Y - S.At.Y, 0.);
    Away = To.Size();
    const double Lamp = FMath::Max(S.At.Z - S.GroundZ, 1.), Eye = FMath::Max(Camera.Z - S.FloorZ, 1.);
    return FVector(S.At.X, S.At.Y, S.FloorZ + Lift) + To * (Lamp / (Lamp + Eye));
}

void UPalmWetGlow::TakeCars(UWorld& World, int32 Eye)
{
    const FVector& Camera = EyeAt[Eye];
    const FVector& Ahead = EyeAhead[Eye];
    TArray<FPalmLampSpot> Spots;
    const bool bDusk = CVarWetGlowDusk.GetValueOnGameThread() != 0;
    // The red and the blue of a police car come first, they are what one looks for on the road.
    TArray<FPalmPoliceFlash> Flashes;
    if (bReal) FPalmPoliceWash::Flashes(bSpare ? 1 : EyesNow > 1 ? 2 : 3, Flashes);
    const int32 Most = (ForCars / EyesNow - Flashes.Num()) / (bSpare ? 4 : 2);
    // The ground under a lamp is the street's. Reckoned from the body, which squats and leans on its springs, it sank under the asphalt, and the streaks with it: they were
    // gone for a third of a second at a time.
    const double Street = PalmBeachTraffic::RoadZ();
    const auto Below = [Street](double LampZ, double Else) { return float(FMath::Abs(LampZ - Street - 80.) < 70. ? Street : Else); };
    // Each of two pictures has cards for two cars only. None goes to a car outside of it, and the first are for his own: it is what the film is about, and any police car nearer to that lens had taken them.
    const APlayerController* const Mine = EyesNow > 1 ? World.GetFirstPlayerController() : nullptr;
    const AActor* const His = Mine ? Mine->GetPawn() : nullptr;
    if (Zoom <= 1.05 && EyesNow < 2)
    {
        UPalmCarLamps::Shown(World, Camera, Most, Spots);
        for (FPalmLampSpot& Spot : Spots) Spot.GroundZ = Below(Spot.At.Z, Spot.GroundZ);
    }
    else
    {
        // The queue beside the camera is not in the picture, and the car that comes draws the brighter streak: it is taken before one that drives away.
        TArray<FPalmLitCar> Cars;
        UPalmCarLamps::Lit(World, Camera, Reach * Zoom, 40, Cars);
        TArray<TPair<double, int32>, TInlineAllocator<40>> Order;
        for (int32 C = 0; C < Cars.Num(); ++C)
            if (const FVector To = Cars[C].At[0] - Camera; (To | Ahead) > To.Size() * Within) Order.Emplace(To.Size() * ((To | Cars[C].Ahead) < 0. ? 1. : 1.6) * (His && Cars[C].Car.Get() == His ? .2 : 1.), C);
        Order.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key < B.Key; });
        for (int32 K = 0; K < FMath::Min(Order.Num(), Most); ++K)
        {
            const FPalmLitCar& Car = Cars[Order[K].Value];
            const bool bHead = ((Camera - Car.At[0]) | Car.Ahead) > 0.;
            if (bDusk && !bHead && ((Camera - Car.At[2]) | Car.Ahead) >= 0.) continue;       // beside it: one sees neither end
            for (int32 Which = bHead ? 0 : 2, End = Which + 2; Which < End; ++Which)
            {
                if (Car.Broken & (1 << Which)) continue;            // a crash has put it out
                FPalmLampSpot& Spot = Spots.AddDefaulted_GetRef();
                Spot.At = Car.At[Which];
                Spot.bHead = bHead;
                Spot.Which = Which;
                Spot.GroundZ = Below(Spot.At.Z, Spot.At.Z - 62.);
                Spot.Car = Car.Car;
            }
        }
    }
    const int32 Plain = Spots.Num();
    // In the evening the tail lamps are not yet as strong as at night, and the red on the road was brighter than the lamp over it.
    const float Tail = !bReal ? .5f : bDusk ? FMath::Lerp(.42f, .8f, FMath::SmoothStep(.3f, .9f, PalmCity::Dark(&World))) : .8f;
    for (const FPalmPoliceFlash& Flash : Flashes)
    {
        FPalmLampSpot& Spot = Spots.AddDefaulted_GetRef();
        Spot.At = Flash.At;
        Spot.Which = 4 + Flash.Side;
        Spot.GroundZ = FMath::Abs(Flash.GroundZ - Street) < 25. ? float(Street) : Flash.GroundZ;
        Spot.Car = Flash.Car;
    }
    for (int32 I = 0; I < ForCars; ++I) if (EyeOf(I) == Eye) Streaks[I].bWanted = false;
    for (int32 Pass = 0; Pass < 2; ++Pass)
        for (int32 K = 0; K < Spots.Num(); ++K)
        {
            const int32 Nth = (K + Plain) % Spots.Num();
            FPalmLampSpot& Spot = Spots[Nth];
            if (!Spot.Car.IsValid()) continue;
            const FPalmPoliceFlash* const Flash = Nth >= Plain ? &Flashes[Nth - Plain] : nullptr;
            FStreak* Place = nullptr;
            for (int32 I = 0; I < ForCars && !Place; ++I)
                if (EyeOf(I) != Eye) continue;
                else if (Pass == 0 ? Streaks[I].bUsed && Streaks[I].Car == Spot.Car && Streaks[I].Which == Spot.Which : !Streaks[I].bUsed) Place = &Streaks[I];
            if (!Place) continue;
            if (Pass == 1)
            {
                *Place = FStreak();
                Place->bUsed = true;
                Place->Car = Spot.Car;
                Place->Which = Spot.Which;
                Place->Tint = Flash ? Flash->Tint : Spot.bHead ? FLinearColor(1.f, .84f, .6f) : FLinearColor(1.f, .05f, .02f);
            }
            // So deep a red is dark for its strength, but no streak may outshine its lamp. Every time, for the switch may have been thrown since.
            // It is nearly all one sees of the lamp on the road (PalmPoliceWash.cpp), so it is strong, most of all from a street away; wider than this it was a patch and no upright streak.
            const float Close = Flash ? 1.f - FMath::SmoothStep(700.f, 1700.f, float(FVector::Dist2D(Camera, Spot.At))) : 0.f;
            Place->Wide = Flash ? FMath::Lerp(1.2f, 1.35f, Close) : 1.f;
            // The lamps of a car shine ahead and behind: from beside it, where one does not see them, a red streak lay on the road that came from nowhere.
            const float Faces = Flash || !bLong || !bDusk ? 1.f : FMath::SmoothStep(.05f, .4f, float(FVector::DotProduct((Camera - Spot.At).GetSafeNormal2D(), Spot.Car->GetActorForwardVector()) * (Spot.bHead ? 1. : -1.)));
            Place->Strength = Flash ? FMath::Lerp(3.2f, 2.2f, Close) * Flash->Power : (Spot.bHead ? (bReal ? 1.f : .85f) : Tail) * Faces;
            Place->At = Spot.At;
            Place->GroundZ = Place->FloorZ = Spot.GroundZ;
            if (!bLong) Place->Blocked = 0;
            else if (Pass == 1) { Place->Blocked = 1; CheckCar(World, Camera, *Place); }
            Place->bWanted = true;
            Place->bVisible = Place->Blocked < 2;       // the depth hides what stands before the streak itself
            Spot.Car.Reset();
        }
    if (!bLong) return;
    int32 Looks = 2;
    for (int32 K = 0; K < ForCars && Looks > 0; ++K)
    {
        CarAt = (CarAt + 1) % ForCars;
        if (EyeOf(CarAt) == Eye && Streaks[CarAt].bUsed && Streaks[CarAt].bWanted) { CheckCar(World, Camera, Streaks[CarAt]); --Looks; }
    }
}

// Where another car stands between a lamp and the place on the ground that would show it, one sees that car's dark underside there. What is as thin as a post
// has passed by the next look; a wall has not.
void UPalmWetGlow::CheckCar(UWorld& World, const FVector& Camera, FStreak& S)
{
    double Away = 0.;
    const FVector Place = Mirror(S, Camera, Away) + FVector(0., 0., 22.);      // over the kerb
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmWetGlowCar), false, S.Car.Get());
    FHitResult Hit;
    if (!World.LineTraceSingleByChannel(Hit, S.At, Place, ECC_Visibility, Query)) S.Blocked = 0;
    else S.Blocked = Cast<APalmVehicle>(Hit.GetActor()) ? 2 : FMath::Min(S.Blocked + 1, 2);
}

void UPalmWetGlow::TakeLamps(UWorld& World, int32 Eye)
{
    const FVector& Camera = EyeAt[Eye];
    const FVector& Ahead = EyeAhead[Eye];
    const int32 Count = FPalmBeachLook::LampCount(&World);
    for (int32 K = 0; K < 64 && LampAt < Count; ++K, ++LampAt)
    {
        FPalmBeachLook::FLampSeen Lamp;
        if (!FPalmBeachLook::LampAt(&World, LampAt, Lamp) || !Lamp.Light->IsVisible() || Lamp.Light->Intensity <= .4f * Lamp.Own) continue;       // in the dusk they come on one by one
        const FVector To = Lamp.Light->GetComponentLocation() - Camera;
        const double Away = To.SizeSquared();
        // The lamps behind him count for twice as far, but the nearest keep their streaks: he may turn round.
        const bool bAside = bLong && ((To | Ahead) < -200. || (Zoom > 1.05 && (To | Ahead) < To.Size() * Within));
        if (Away < FMath::Square(bLong ? LongReach * Zoom : Reach) && !Useless.Contains(Lamp.Light)) Found.Add({bAside ? Away * 4. : Away, Lamp.Light});
    }
    if (LampAt < Count) return;
    LampAt = 0;
    if (EyesNow > 1) LampEye = 1 - LampEye;
    TakeSigns(World, Camera, Ahead);
    Found.Sort([](const FNear& A, const FNear& B) { return A.Away < B.Away; });
    if (const int32 Most = ForLamps / EyesNow / (bSpare ? 2 : 1); Found.Num() > Most) Found.SetNum(Most);
    for (int32 I = ForCars; I < Streaks.Num(); ++I)
    {
        FStreak& S = Streaks[I];
        if (EyeOf(I) != Eye) continue;
        const int32 At = S.bUsed ? Found.IndexOfByPredicate([&S](const FNear& Each) { return Each.Sign == S.Sign && Each.Lamp == S.Lamp; }) : INDEX_NONE;
        S.bWanted = At != INDEX_NONE;
        if (S.bWanted) Found.RemoveAt(At);
    }
    int32 Looks = 6;        // new ones cost a look down each; the rest come with the next round
    for (const FNear& Each : Found)
    {
        const ULocalLightComponent* Light = Each.Lamp.Get();
        FStreak* Place = Streaks.GetData() + ForCars;
        while (Place < Streaks.GetData() + Streaks.Num() && (Place->bUsed || EyeOf(int32(Place - Streaks.GetData())) != Eye)) ++Place;
        if (Each.Sign != 0)
        {
            const FPalmSignSpot* const Spot = SignSpots.FindByPredicate([&Each](const FPalmSignSpot& One) { return One.Id == Each.Sign; });
            if (!Spot || Place == Streaks.GetData() + Streaks.Num()) continue;
            *Place = FStreak();
            Place->bUsed = Place->bWanted = true;
            Place->Sign = Spot->Id;
            Place->At = Spot->At;
            Place->GroundZ = Place->FloorZ = float(PalmBeachTraffic::RoadZ());
            // As bright as its letters and as pale, it was pink paint spilt on the road: a road shows the colour of a tube and not the white in its heart, and less of it than the tube has.
            Place->Tint = FLinearColor(FMath::Pow(Spot->Tint.R, 1.6f), FMath::Pow(Spot->Tint.G, 1.6f), FMath::Pow(Spot->Tint.B, 1.6f));
            Place->Strength = .42f;
            Place->Wide = 1.1f;
            continue;
        }
        if (!Light || Place == Streaks.GetData() + Streaks.Num() || Looks-- <= 0) break;
        const FVector At = Light->GetComponentLocation();
        FHitResult Hit;
        const FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmWetGlowGround), false);
        // Straight down there may be its own lantern, its post or an awning: then a little nearer to the camera.
        const FVector Aside = FVector(Camera.X - At.X, Camera.Y - At.Y, 0.).GetSafeNormal() * 160.;
        bool bGround = false;
        for (int32 Try = 0; Try < 2 && !bGround; ++Try)
        {
            const FVector From = At + Aside * Try;
            bGround = World.LineTraceSingleByObjectType(Hit, From - FVector(0., 0., 60.), From - FVector(0., 0., 1300.), FCollisionObjectQueryParams(ECC_WorldStatic), Query)
                && !Hit.bStartPenetrating && Hit.ImpactNormal.Z >= .9 && At.Z - Hit.ImpactPoint.Z >= 150.;
        }
        if (!bGround) { Useless.Add(Each.Lamp); continue; }
        *Place = FStreak();
        Place->bUsed = Place->bWanted = true;
        Place->Lamp = Each.Lamp;
        Place->At = At;
        Place->GroundZ = Place->FloorZ = float(Hit.ImpactPoint.Z);
        FLinearColor Colour = FLinearColor(Light->LightColor) * (Light->bUseTemperature ? FLinearColor::MakeFromColorTemperature(Light->Temperature) : FLinearColor::White);
        Place->Tint = Colour / FMath::Max(Colour.GetMax(), .01f);
        Place->Strength = .8f;
    }
    Found.Reset();
}

// One streak of a street lamp a frame: can the lamp be seen from here, and how high is the ground where the streak lies?
void UPalmWetGlow::CheckOne(UWorld& World, const AActor* His)
{
    for (int32 K = 0; K < ForLamps; ++K)
    {
        CheckAt = (CheckAt + 1) % ForLamps;
        FStreak& S = Streaks[ForCars + CheckAt];
        const FVector& Camera = EyeAt[EyeOf(ForCars + CheckAt)];
        if (!S.bUsed || !S.bWanted) continue;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmWetGlowSight), false, His);
        FHitResult Hit;
        S.bVisible = !World.LineTraceSingleByChannel(Hit, Camera, S.At, ECC_Visibility, Query) || FVector::DistSquared(Hit.ImpactPoint, S.At) < FMath::Square(120.);     // its own lantern
        if (S.bVisible)
        {
            double Away = 0.;
            const FVector Place = Mirror(S, Camera, Away);
            if (World.LineTraceSingleByObjectType(Hit, Place + FVector(0., 0., 120.), Place - FVector(0., 0., 200.), FCollisionObjectQueryParams(ECC_WorldStatic), Query) && !Hit.bStartPenetrating && Hit.ImpactNormal.Z > .9)
                S.FloorZ = float(Hit.ImpactPoint.Z);
            else S.bVisible = false;
        }
        return;
    }
}

void UPalmWetGlow::Look(int32 Eye)
{
    Zoom = bLong && CVarWetGlowFar.GetValueOnGameThread() != 0 ? FMath::Clamp(.4663 / FMath::Tan(EyeHalf[Eye]), 1., 2.) : 1.;
    Within = FMath::Cos(EyeHalf[Eye] + .1);
}

void UPalmWetGlow::Step(UWorld& World, float Wet, float Dark, float DeltaTime)
{
    // Here, because the weather has just told the look how wet it is: a puddle that is to be faint must not be seen full for a frame.
    if (UPalmStreetWater* const Water = World.GetSubsystem<UPalmStreetWater>()) Water->Parch(World, DeltaTime);
    const float Power = FMath::Max(CVarWetGlow.GetValueOnGameThread(), 0.f) * FMath::Clamp((Wet - .05f) / .6f, 0.f, 1.f) * FMath::Clamp((Dark - .15f) / (CVarWetGlowDusk.GetValueOnGameThread() != 0 ? .26f : .5f), 0.f, 1.f);
    const APlayerController* PC = World.GetFirstPlayerController();
    PalmViews::FPicture Pictures[2];
    const int32 Eyes = Power > 0.f && Streaks.Num() > 0 ? PalmViews::Of(World, Pictures) : 0;
    if (Eyes == 0 || !PC) { Hide(); return; }
    bShown = true;
    Time += DeltaTime;
    if (const bool bWant = CVarWetGlowRest.GetValueOnGameThread() != 0; bWant != bRests)
    {
        UE_LOG(LogTemp, Display, TEXT("PALM_WETGLOW_REST was=%d frames=%u laid=%lld left=%lld"), bRests ? 1 : 0, Ticks, Laid, Left);
        bRests = bWant;
        Ticks = 0;
        Laid = Left = 0;
    }
    ++Ticks;
    if (Eyes != EyesNow)
    {
        EyesNow = Eyes;
        LampEye = LampAt = 0;
        Found.Reset();
        UE_LOG(LogTemp, Display, TEXT("PALM_WETGLOW eyes=%d"), EyesNow);
    }
    for (int32 E = 0; E < EyesNow; ++E) { EyeAt[E] = Pictures[E].At; EyeAhead[E] = Pictures[E].Ahead; EyeHalf[E] = Pictures[E].Half; }
    if (const bool bNow = CVarWetGlowLong.GetValueOnGameThread() != 0, bAsk = WantsReal(); bNow != bLong || bAsk != bReal) Dress(bNow, bAsk);
    for (int32 E = 0; E < EyesNow; ++E) { Look(E); TakeCars(World, E); }
    Look(LampEye);
    TakeLamps(World, LampEye);
    CheckOne(World, PC->GetPawn());

    int32 CarsNow = 0, LampsNow = 0, SignsNow = 0;
    for (int32 I = 0; I < Streaks.Num(); ++I)
    {
        FStreak& S = Streaks[I];
        if (!S.bUsed) continue;
        const bool bCar = I < ForCars;
        const FVector& Camera = EyeAt[EyeOf(I)];
        if (EyesNow > 1) Look(EyeOf(I));
        S.Share = FMath::FInterpConstantTo(S.Share, S.bWanted && S.bVisible ? 1.f : 0.f, DeltaTime, 3.3f);
        if (S.Share <= 0.f && !S.bWanted) { S.bUsed = false; Cards[I]->SetVisibility(false); continue; }
        double Away = 0.;
        FVector Place = Mirror(S, Camera, Away);
        const double Lamp = FMath::Max(S.At.Z - S.GroundZ, 1.), Eye = FMath::Max(Camera.Z - S.FloorZ, 1.), Steep = (Lamp + Eye) / FMath::Max(Away, 1.);
        const float Near = FMath::Clamp(float(Away) / 400.f, 0.f, 1.f), Far = 1.f - FMath::SmoothStep(.7f, 1.f, float(Away / ((bLong && !bCar ? LongReach : Reach) * Zoom)));
        const float Flat = bLong && !bReal ? FMath::Clamp(1.15f - .55f * float(Steep), .25f, 1.f) : 1.f;      // seen from above, water throws back little
        float Glow = Power * S.Strength * S.Share * Near * Far * Flat * (Camera.Z - S.FloorZ > 20. ? 1.f : 0.f);
        if (bCar && S.Which >= 4 && S.bWanted && S.bVisible) Glow = FMath::Max(Glow, .003f);       // between two flashes it stays, a thing that comes and goes is made anew each time
        Cards[I]->SetVisibility(Glow > .002f);
        if (Glow <= .002f) continue;
        (bCar ? CarsNow : S.Sign != 0 ? SignsNow : LampsNow)++;
        // Much tint and little glow: the material's own heart is white, and a tail lamp's streak has to be red.
        // The better kind has neither that heart nor any need to shimmer: it breaks anew wherever he goes.
        const float Shimmer = 1.f + .12f * FMath::Sin(Time * 7.f + I * 2.4f) * FMath::Sin(Time * 3.1f + I);
        UMaterialInstanceDynamic* const Look = bReal ? Waters[I] : Glows[I];
        if (S.GlowShown < 0.f) Look->SetVectorParameterValue(TEXT("Tint"), bReal ? S.Tint : S.Tint * 8.f);
        if (const float Shown = bReal ? Glow : Glow * Shimmer / 8.f; FMath::Abs(Shown - S.GlowShown) > .02f * FMath::Max(S.GlowShown, 0.f)) { S.GlowShown = Shown; Look->SetScalarParameterValue(TEXT("Glow"), Shown); }
        const double Yaw = FMath::RadiansToDegrees(FMath::Atan2(Camera.Y - S.At.Y, Camera.X - S.At.X));
        if (bReal) { Lay(I, S, Camera, Away, Yaw, FMath::Clamp(Wet, 0.f, 1.f)); continue; }
        FVector2D Size(FMath::Min(FMath::Clamp(Away * .4, 150., 1000.), Away), FMath::Clamp(Away * .03, 45., bCar ? 90. : 130.));
        if (bLong)
        {
            const double Slope = FMath::Lerp(Moist, Soaked, double(Wet)), Tilt = FMath::Max(Slope * Away * FMath::Min(1. + Steep * Steep, 3.), 1.);
            const double From = StreakEnd(Lamp, Eye, Tilt), To = StreakEnd(Lamp, Eye, -Tilt);
            Place = FVector(FMath::Lerp(S.At.X, Camera.X, (From + To) * .5), FMath::Lerp(S.At.Y, Camera.Y, (From + To) * .5), S.FloorZ + Lift);
            Size.Y = Slope * 1.1 * Lamp * Eye / (Lamp + Eye) + (bCar ? 14. : 10.);
            Size.X = FMath::Max((To - From) * Away, Size.Y);
        }
        if (FVector::DistSquared(Place, S.PlaceShown) < 2. && FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw, S.YawShown)) < .2 && FMath::Abs(Size.X - S.SizeShown.X) < 4.) continue;
        S.PlaceShown = Place;
        S.YawShown = Yaw;
        S.SizeShown = Size;
        Cards[I]->SetWorldTransform(FTransform(FRotator(0., Yaw, 0.), Place, FVector(Size.X / 100., Size.Y / 100., 1.)));
    }
    if (!bSaid && CarsNow + LampsNow > 0 && Time > 1.f)
    {
        bSaid = true;
        UE_LOG(LogTemp, Display, TEXT("PALM_WETGLOW cars=%d lamps=%d of=%d wet=%.2f dark=%.2f"), CarsNow, LampsNow, FPalmBeachLook::LampCount(&World), Wet, Dark);
    }
    if (!bSaidSigns && SignsNow > 0)
    {
        bSaidSigns = true;
        UE_LOG(LogTemp, Display, TEXT("PALM_WETSIGNS shown=%d of=%d lamps=%d wet=%.2f dark=%.2f power=%.2f"), SignsNow, SignSpots.Num(), LampsNow, Wet, Dark, Power);
    }
}

FString UPalmWetGlow::Status() const
{
    int32 Now[2] = {};
    for (int32 I = 0; I < Streaks.Num(); ++I) if (Streaks[I].bUsed && Streaks[I].Share > 0.f) ++Now[I < ForCars ? 0 : 1];
    return FString::Printf(TEXT("car_streaks=%d lamp_streaks=%d useless=%d"), Now[0], Now[1], Useless.Num());
}
