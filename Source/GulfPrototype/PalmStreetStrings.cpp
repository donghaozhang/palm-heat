#include "PalmStreetStrings.h"

#include "PalmCityState.h"
#include "PalmMap.h"
#include "PalmMapBeachTraffic.h"
#include "PalmTiny.h"
#include "PHConv.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
TAutoConsoleVariable<int32> CVarStrings(TEXT("palm.Strings"), 1, TEXT("1 = bulbs, lanterns, pennants or neon arches hang over the streets behind the hotels, another kind in every block. 0 = none."));
TAutoConsoleVariable<int32> CVarStringLights(TEXT("palm.Strings.Lights"), 2, TEXT("How many of the nearest spans throw their colour on the street at night, 0 to 4. The others only shine."));
TAutoConsoleVariable<float> CVarStringBright(TEXT("palm.Strings.Bright"), 1.f, TEXT("The brightness of the bulbs, lanterns and arches, times this."));
TAutoConsoleVariable<float> CVarStringFar(TEXT("palm.Strings.Far"), 700.f,
    TEXT("From how many metres away they are seen. Longer than the longest of these streets, so that none springs up ahead of whoever drives down it. It was 240."));

/** In centimetres. */
float FarOf() { return FMath::Clamp(CVarStringFar.GetValueOnGameThread(), 50.f, 3000.f) * 100.f; }

struct FLaneRow { int32 Lane, Style; };
const FLaneRow Lanes[] = {
#define PALM_DRESS_LANE(Lane, Style) {Lane, Style},
#include "PalmMapBeach_Dress.inl"
    {-1, 0}};

constexpr double Reach = 845.;          // from the middle of the road to a post, 45 cm behind the kerb
constexpr double High = 640., Cell = 1500.;
constexpr double LightsHigh = 430.;

// A pole or a tube from one point to another, with four sides.
void Rod(FPalmTiny& Shape, const FVector& A, const FVector& B, double Half, int32 Slot)
{
    const FVector Way = (B - A).GetSafeNormal();
    const FVector Side = (FMath::Abs(Way.Z) > .9 ? FVector::ForwardVector : FVector::UpVector) ^ Way, U = Side.GetSafeNormal() * Half, V = (Way ^ Side).GetSafeNormal() * Half;
    const FVector Round[4] = {U + V, V - U, -U - V, U - V};
    for (int32 I = 0; I < 4; ++I) Shape.Quad(A + Round[I], B + Round[I], B + Round[(I + 1) & 3], A + Round[(I + 1) & 3], Slot);
}

void Drop(FPalmTiny& Shape, const FVector& At, double R, int32 Slot)
{
    // Six sides and a belt in the middle: with four and none it was a diamond when seen from near by.
    constexpr int32 Sides = 6;
    FVector Round[Sides];
    for (int32 I = 0; I < Sides; ++I) Round[I] = FVector(FMath::Cos(UE_DOUBLE_TWO_PI * I / Sides), FMath::Sin(UE_DOUBLE_TWO_PI * I / Sides), 0.) * R * .92;
    const FVector Up = At + FVector(0., 0., R * .42), Low = At - FVector(0., 0., R * .48);
    for (int32 I = 0; I < Sides; ++I)
    {
        const FVector &A = Round[I], &B = Round[(I + 1) % Sides];
        Shape.Tri(Up + A, Up + B, At + FVector(0., 0., R), Slot);
        Shape.Quad(Up + A, Up + B, Low + B, Low + A, Slot);
        Shape.Tri(Low + B, Low + A, At - FVector(0., 0., R * 1.15), Slot);
    }
}

FVector Hung(const FVector& A, const FVector& B, double Sag, double T) { return FMath::Lerp(A, B, T) - FVector(0., 0., Sag * 4. * T * (1. - T)); }

void Cable(FPalmTiny& Shape, const FVector& A, const FVector& B, double Sag, int32 Slot)
{
    for (int32 I = 0; I < 10; ++I) Rod(Shape, Hung(A, B, Sag, I / 10.), Hung(A, B, Sag, (I + 1) / 10.), 1.4, Slot);
}

// It goes into the ground a little, for the pavement is not level.
void Post(FPalmTiny& Shape, const FVector& Top, int32 Slot)
{
    Rod(Shape, FVector(Top.X, Top.Y, -40.), Top + FVector(0., 0., 12.), 5., Slot);
    Shape.Box(FVector(Top.X, Top.Y, 12.), FVector(13., 13., 14.), Slot);
}

// Upright, around its own middle: a ring's X is the height here.
void Lantern(FPalmTiny& Shape, const FVector& At, double Size, int32 Body, int32 Trim)
{
    constexpr int32 Sides = 8;
    const double Wide[] = {.42, .86, 1., .86, .42}, Up[] = {-.72, -.42, 0., .42, .72};
    const auto P = [&](int32 Ring, int32 S) { const double A = 2. * UE_DOUBLE_PI * (S % Sides) / Sides; return At + FVector(FMath::Cos(A) * Wide[Ring], FMath::Sin(A) * Wide[Ring], Up[Ring]) * Size; };
    for (int32 R = 0; R < 4; ++R) for (int32 S = 0; S < Sides; ++S) Shape.Quad(P(R, S), P(R, S + 1), P(R + 1, S + 1), P(R + 1, S), Body);
    Shape.Box(At + FVector(0., 0., Size * .78), FVector(Size * .4, Size * .4, Size * .08), Trim);
    Shape.Box(At - FVector(0., 0., Size * .78), FVector(Size * .4, Size * .4, Size * .08), Trim);
    Rod(Shape, At - FVector(0., 0., Size * .8), At - FVector(0., 0., Size * 1.6), 2.2, Trim);
}
}

void UPalmStreetStrings::Deinitialize()
{
    Holder = nullptr;       // it goes with the world
    Clear();
    Super::Deinitialize();
}

void UPalmStreetStrings::Clear()
{
    if (IsValid(Holder)) Holder->Destroy();
    Holder = nullptr;
    Paints.Reset();
    Glow.Reset();
    Meshes.Reset();
    Spans.Reset();
    Lit.Reset();
    Best.Reset();
    for (float& Each : Shown) Each = -1.f;
    Stage = EStage::Waits;
    Began = -1.;
    ShineAt = ChooseAt = Seconds = 0.;
    Next = Refused = 0;
}

void UPalmStreetStrings::Plan()
{
    // One kind a block, in the order the table names them; neighbours differ.
    constexpr ETheme Order[] = {Lanterns, Neon, Bulbs, Bulbs, Pennants, Neon};
    int32 Block = 0;
    for (const FLaneRow& Row : Lanes)
    {
        if (Row.Lane < 0 || Row.Lane >= PalmBeachTraffic::LaneCount()) continue;
        const ph::traffic::GraphLane& Lane = PalmBeachTraffic::Lane(Row.Lane);
        FVector A = PH::ToUE(Lane.a), B = PH::ToUE(Lane.b);
        A.Z = B.Z = PalmBeachTraffic::RoadZ() + 18.;
        const double Long = FVector::Dist(A, B);
        if (Long < 2000.) continue;
        const FVector Way = (B - A) / Long, Right(-Way.Y, Way.X, 0.);
        if (Way.Y + Way.X <= 0.) continue;          // the other side of the same street
        const ETheme Theme = Order[Block % UE_ARRAY_COUNT(Order)];
        const FQuat Along = FRotator(0., Way.Rotation().Yaw, 0.).Quaternion();
        // Between the palms and the lamps of UPalmWestEnd, which stand by the same measure.
        const double From = Way | A, Low = From + 800. + Cell * .5, Top = (Way | B) - 800. - Cell * .5;
        int32 K = 0;
        for (double M = FMath::CeilToDouble((Low - 1125.) / Cell) * Cell + 1125.; M < Top; M += Cell, ++K)
            Spans.Add({Theme, Block, K % 3, FTransform(Along, A + Way * (M - From) - Right * 240.)});
        ++Block;
    }
}

bool UPalmStreetStrings::Shape()
{
    if (Paints.Num() == 0)
    {
        const FLinearColor Tints[] = {{.025f, .025f, .03f}, {.42f, .28f, .05f}, {.75f, .05f, .10f}, {.02f, .38f, .42f}, {.85f, .42f, .03f}, {.62f, .60f, .55f}};
        for (const FLinearColor& Tint : Tints) Paints.Add(PalmTinyPaint(this, Tint, .6f));
        for (int32 G = 0; G < Glows; ++G) Glow.Add(PalmTinyLight(this, FLinearColor::Black));
        return false;
    }
    const auto Paint = [this](int32 I) { return Paints[I].Get(); };
    const auto Light = [this](int32 I) { return static_cast<UMaterialInterface*>(Glow[I].Get()); };
    FPalmTiny Made;
    TArray<UMaterialInterface*, TInlineAllocator<8>> Slots;
    const FVector Near(0., -Reach, High), Far(0., Reach, High);
    switch (Meshes.Num())
    {
    case Bulbs:
    {
        // From this post to the one across, half a cell further, and back: the next cell goes on where this one ends.
        const FVector First(-Cell * .5, -Reach, High), Last(Cell * .5, -Reach, High);
        for (const FVector& End : {First, Last})
        {
            Cable(Made, End, Far, 95., 0);
            for (int32 I = 1; I < 15; ++I) Drop(Made, Hung(End, Far, 95., I / 15.) - FVector(0., 0., 9.), 6.5, 1);
        }
        Post(Made, First, 0);
        Post(Made, Last, 0);         // the next cell puts its first post in the same place
        Post(Made, Far, 0);
        Slots = {Paint(0), Light(Bulb)};
        break;
    }
    case Lanterns:
        Cable(Made, Near, Far, 80., 0);
        for (int32 I = 1; I < 7; ++I)
        {
            const FVector At = Hung(Near, Far, 80., I / 7.) - FVector(0., 0., 62.);
            Rod(Made, At, At + FVector(0., 0., 62.), .8, 0);
            Lantern(Made, At, I & 1 ? 44. : 34., I & 1 ? 2 : 3, 1);
        }
        for (const FVector& End : {Near, Far}) { Post(Made, End, 0); Lantern(Made, FVector(0., End.Y * .985, 330.), 24., 3, 1); }
        Slots = {Paint(0), Paint(1), Light(Red), Light(Gold)};
        break;
    case Pennants:
    {
        const FVector First(-Cell * .5, -Reach, High), Last(Cell * .5, -Reach, High);
        for (const FVector& End : {First, Last})
        {
            Cable(Made, End, Far, 105., 0);
            for (int32 I = 1; I < 30; ++I)
            {
                const FVector A = Hung(End, Far, 105., (I - .42) / 30.), B = Hung(End, Far, 105., (I + .42) / 30.);
                // Some are blown aside a little.
                Made.Tri(A, B, (A + B) * .5 + FVector(9. * FMath::Sin(I * 1.7), 5. * FMath::Sin(I * 2.9), -58.), 2 + I % 4);
                if (I % 5 == 0) Drop(Made, A - FVector(0., 0., 8.), 6., 1);
            }
        }
        Post(Made, First, 0);
        Post(Made, Last, 0);         // the next cell puts its first post in the same place
        Post(Made, Far, 0);
        Slots = {Paint(0), Light(Bulb), Paint(2), Paint(3), Paint(4), Paint(5)};
        break;
    }
    case Neon:
    {
        const auto Arch = [](double T, double In) { const double A = UE_DOUBLE_PI * T; return FVector(0., -FMath::Cos(A) * (Reach - In), 470. - In * .5 + FMath::Sin(A) * (250. - In * .5)); };
        for (int32 I = 0; I < 14; ++I)
        {
            Rod(Made, Arch(I / 14., 0.), Arch((I + 1) / 14., 0.), 7., 0);
            for (const double X : {-11., 11.}) Rod(Made, Arch(I / 14., 0.) + FVector(X, 0., 0.), Arch((I + 1) / 14., 0.) + FVector(X, 0., 0.), 3., 1);
            Rod(Made, Arch(I / 14., 34.), Arch((I + 1) / 14., 34.), 3., 2);
        }
        for (const double Side : {-Reach, Reach})
        {
            Post(Made, FVector(0., Side, 470.), 0);
            for (const double X : {-11., 11.}) Rod(Made, FVector(X, Side, 90.), FVector(X, Side, 470.), 3., 1);
        }
        // A star hangs in the middle, to be read from both sides.
        FVector Star[10];
        for (int32 I = 0; I < 10; ++I)
        {
            const double A = UE_DOUBLE_PI * I / 5., R = I & 1 ? 26. : 62.;
            Star[I] = FVector(0., FMath::Sin(A) * R, 585. + FMath::Cos(A) * R);
        }
        for (int32 I = 0; I < 10; ++I) Rod(Made, Star[I], Star[(I + 1) % 10], 3., 2);
        Rod(Made, FVector(0., 0., 640.), FVector(0., 0., 705.), 1.2, 0);
        Slots = {Paint(0), Light(TubeA), Light(TubeB)};
        break;
    }
    default: return true;
    }
    Meshes.Add(Made.Make(this, Slots));
    PalmCity::Did(TEXT("street string"));
    return Meshes.Num() >= Themes;
}

// Four a frame: both posts need pavement under them.
void UPalmStreetStrings::Place()
{
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmStrings), false);
    for (int32 Left = 4; Left > 0 && Next < Spans.Num(); --Left)
    {
        FSpan& Span = Spans[Next];
        const bool bZigzag = Span.Theme == Bulbs || Span.Theme == Pennants;
        bool bGood = true;
        double Ground = 0.;
        for (const double Side : {-Reach, Reach})
        {
            const FVector At = Span.At.TransformPosition(FVector(bZigzag && Side < 0. ? -Cell * .5 : 0., Side, 0.));
            FHitResult Hit;
            bGood &= !PalmBeachTraffic::OnCarriageway(At.X, At.Y)
                && GetWorld()->LineTraceSingleByObjectType(Hit, At + FVector(0., 0., 250.), At - FVector(0., 0., 80.), FCollisionObjectQueryParams(ECC_WorldStatic), Query)
                && !Hit.bStartPenetrating && Hit.ImpactNormal.Z > .9;
            Ground += Hit.ImpactPoint.Z * .5;
        }
        if (!bGood) { Spans.RemoveAt(Next); ++Refused; continue; }
        FVector At = Span.At.GetLocation();
        At.Z = Ground;
        Span.At.SetLocation(At);
        ++Next;
    }
    if (Next >= Spans.Num()) { Next = 0; Stage = EStage::Hangs; }
}

// One part a frame: the spans of a block that look alike.
void UPalmStreetStrings::Hang()
{
    const int32 Block = Next / 3, Phase = Next % 3;
    ++Next;
    int32 Blocks = 0;
    TArray<FTransform> At;
    ETheme Theme = Bulbs;
    for (const FSpan& Span : Spans)
    {
        Blocks = FMath::Max(Blocks, Span.Block + 1);
        if (Span.Block != Block || (Span.Theme == Neon ? Span.Phase : 0) != Phase) continue;
        Theme = Span.Theme;
        At.Add(Span.At);
    }
    if (Block >= Blocks) { Next = 0; Stage = EStage::Stands; return; }
    if (At.Num() == 0 || !Meshes[Theme]) return;
    UInstancedStaticMeshComponent* const Part = PalmTinyMany(Holder, Meshes[Theme], false, false);
    if (!Part) return;
    if (Theme == Neon) { Part->SetMaterial(1, Glow[TubeA + Phase]); Part->SetMaterial(2, Glow[TubeB + Phase]); }
    FarNow = FarOf();
    Part->SetCullDistances(FMath::RoundToInt32(FarNow) - 2000, FMath::RoundToInt32(FarNow));
    Part->AddInstances(At, false, true);
    Part->RegisterComponent();
    PalmCity::Did(TEXT("street string"), At.Num());
}

void UPalmStreetStrings::Shine(double Now)
{
    const float Dark = PalmCity::Dark(GetWorld());
    const float Part = CVarStringBright.GetValueOnGameThread() * (UPalmMapStage::DayRaised(GetWorld()) ? .1f : FMath::Lerp(.55f, 1.f, Dark));
    const FLinearColor Colours[3] = {{12.f, 6.6f, 2.5f}, {2.7f, .20f, .05f}, {3.1f, 1.45f, .22f}};
    const auto Set = [&](int32 I, const FLinearColor& Colour, float Level)
    {
        if (FMath::Abs(Level - Shown[I]) < .012f || !Glow[I]) return;
        Shown[I] = Level;
        Glow[I]->SetVectorParameterValue(TEXT("Glow"), Colour * Level);
    };
    for (int32 I = Bulb; I <= Gold; ++I) Set(I, Colours[I], Part);
    for (int32 P = 0; P < 3; ++P)
    {
        // The light runs from arch to arch; the inner tube follows half a step behind.
        const auto Wave = [&](double Shift) { return .32f + .95f * FMath::Square(FMath::Max(0.f, float(FMath::Cos((Now * .85 - (P + Shift) / 3.) * 2. * UE_DOUBLE_PI)))); };
        Set(TubeA + P, FLinearColor(9.f, .75f, 4.2f), Part * Wave(0.));
        Set(TubeB + P, FLinearColor(.45f, 5.6f, 8.f), Part * Wave(1.5));
    }
}

void UPalmStreetStrings::Lights(float DeltaSeconds, double Now)
{
    const APlayerController* const PC = GetWorld()->GetFirstPlayerController();
    if (!PC || !PC->PlayerCameraManager || Spans.Num() == 0) return;
    const int32 Many = FMath::Clamp(CVarStringLights.GetValueOnGameThread(), 0, 4);
    if (Now >= ChooseAt)
    {
        ChooseAt = Now + .25;
        Best.Reset();
        if (Many > 0 && !UPalmMapStage::DayRaised(GetWorld()) && PalmCity::Dark(GetWorld()) > .1f)
        {
            const FVector Near = PC->PlayerCameraManager->GetCameraLocation() + PC->PlayerCameraManager->GetCameraRotation().Vector().GetSafeNormal2D() * 1500.;
            for (int32 Turn = 0; Turn < Many; ++Turn)
            {
                int32 First = INDEX_NONE;
                double Off = FMath::Square(8000.);
                for (int32 I = 0; I < Spans.Num(); ++I)
                    if (const double D = FVector::DistSquared2D(Spans[I].At.GetLocation(), Near); D < Off && !Best.Contains(I)) { Off = D; First = I; }
                if (First == INDEX_NONE) break;
                Best.Add(First);
            }
        }
    }
    if (Lit.Num() < Many && Best.Num() > Lit.Num())
    {
        UPointLightComponent* const Part = NewObject<UPointLightComponent>(Holder, NAME_None, RF_Transient);
        Holder->AddInstanceComponent(Part);
        Part->SetMobility(EComponentMobility::Movable);
        Part->SetupAttachment(Holder->GetRootComponent());
        Part->SetIntensityUnits(ELightUnits::Candelas);
        Part->SetIntensity(0.f);
        Part->SetAttenuationRadius(1500.f);
        Part->SetSourceRadius(60.f);
        Part->SetCastShadows(false);
        Part->MaxDrawDistance = 11000.f;
        Part->MaxDistanceFadeRange = 3000.f;
        Part->SetVisibility(false);
        Part->RegisterComponent();
        Lit.Add({Part});
    }
    const FLinearColor Colours[Themes] = {{1.f, .66f, .34f}, {1.f, .22f, .08f}, {1.f, .62f, .30f}, {1.f, .16f, .60f}};
    for (FLight& Each : Lit)
    {
        UPointLightComponent* const Part = Each.Part.Get();
        if (!Part) continue;
        const bool bStays = Spans.IsValidIndex(Each.Span) && Best.Contains(Each.Span);
        if (!bStays && Each.Level <= 0.f)
        {
            Each.Span = INDEX_NONE;
            for (const int32 Want : Best)
                if (!Lit.ContainsByPredicate([Want](const FLight& L) { return L.Span == Want; })) { Each.Span = Want; break; }
            if (Each.Span == INDEX_NONE) continue;
            Part->SetWorldLocation(Spans[Each.Span].At.TransformPosition(FVector(0., 0., LightsHigh)));
            Part->SetLightColor(Colours[Spans[Each.Span].Theme]);
            Part->SetVisibility(true);
            Each.Level = .01f;
            continue;
        }
        const bool bNeon = Spans.IsValidIndex(Each.Span) && Spans[Each.Span].Theme == Neon;
        const float Was = Each.Level;
        Each.Level = FMath::Clamp(Was + (bStays ? 1.f : -1.f) * DeltaSeconds / .4f, 0.f, 1.f);
        if (Each.Level == Was && !bNeon) continue;
        // Below an arch the street goes from pink to blue with the tubes.
        const float Beat = bNeon ? .5f + .5f * float(FMath::Cos((Now * .85 - Spans[Each.Span].Phase / 3.) * 2. * UE_DOUBLE_PI)) : 0.f;
        if (bNeon) Part->SetLightColor(FMath::Lerp(FLinearColor(.10f, .72f, 1.f), Colours[Neon], Beat));
        Part->SetIntensity((bNeon ? 70.f : 110.f) * Each.Level * CVarStringBright.GetValueOnGameThread());
        if (Each.Level > 0.f) continue;
        Part->SetVisibility(false);
        Each.Span = INDEX_NONE;
    }
}

bool UPalmStreetStrings::Raise()
{
    switch (Stage)
    {
    case EStage::Waits:
        for (float& Each : Shown) Each = -1.f;
        Plan();
        Holder = Spans.Num() ? PalmTinyHolder(*GetWorld()) : nullptr;
        Stage = Holder ? EStage::Shapes : EStage::Nothing;
        if (!Holder) UE_LOG(LogTemp, Display, TEXT("PALM_STRINGS no table"));
        break;
    case EStage::Shapes:
        if (Shape()) Stage = EStage::Places;
        break;
    case EStage::Places:
        if (!Black.bGround) return true;
        Place();
        break;
    case EStage::Hangs:
        Hang();
        break;
    default:
        break;
    }
    return Stage == EStage::Stands || Stage == EStage::Nothing;
}

void UPalmStreetStrings::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UWorld* const World = GetWorld();
    if (!CVarStrings.GetValueOnGameThread())
    {
        if (Stage != EStage::Waits && Stage != EStage::Nothing) Clear();
        return;
    }
    if (Stage == EStage::Nothing || !PalmMap::Of(World).bLanes || !Black.Look(World)) return;
    if (Stage != EStage::Waits && !IsValid(Holder)) { Clear(); return; }
    const double Now = World->GetTimeSeconds();
    if (Stage == EStage::Stands)
    {
        if (Black.bNow || World->IsPaused()) return;
        if (const float Far = FarOf(); Far != FarNow)
        {
            FarNow = Far;
            Holder->ForEachComponent<UInstancedStaticMeshComponent>(false, [Far](UInstancedStaticMeshComponent* Part)
            {
                Part->SetCullDistances(FMath::RoundToInt32(Far) - 2000, FMath::RoundToInt32(Far));
            });
        }
        const APlayerController* const PC = World->GetFirstPlayerController();
        if (Now >= ShineAt && PC && PC->PlayerCameraManager)
        {
            // By the sea nobody sees them.
            const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
            const bool bNear = Spans.ContainsByPredicate([&](const FSpan& Span) { return FVector::DistSquared2D(Span.At.GetLocation(), Eye) < FMath::Square(FarNow + 2000.); });
            ShineAt = Now + (bNear ? 1. / 20. : 1.);
            if (bNear) Shine(Now);
        }
        Lights(DeltaSeconds, Now);
        return;
    }
    if (Stage == EStage::Waits && !Black.bNow)
    {
        if (Began < 0.) Began = Now;
        if (Now < Began + 3.) return;
    }
    const double From = FPlatformTime::Seconds();
    Black.Build([this]() { return Raise(); });
    Seconds += FPlatformTime::Seconds() - From;
    if (Stage != EStage::Stands) return;
    int32 Of[Themes] = {}, Missing = 0;
    for (const FSpan& Span : Spans) ++Of[Span.Theme];
    for (const UStaticMesh* Mesh : Meshes) Missing += Mesh ? 0 : 1;
    UE_LOG(LogTemp, Display, TEXT("PALM_STRINGS done bulbs=%d lanterns=%d pennants=%d neon=%d refused=%d missing=%d ms=%.0f"), Of[Bulbs], Of[Lanterns], Of[Pennants], Of[Neon], Refused, Missing, Seconds * 1000.);
}
