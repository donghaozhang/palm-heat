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
    TEXT("From how many metres away they are seen. Longer than the longest of these streets, so that none springs up ahead of whoever drives down it. 0 = all as it was: 240, one shape for near and far, lit by day, and no lights further ahead."));
TAutoConsoleVariable<int32> CVarStringAhead(TEXT("palm.Strings.Ahead"), 3, TEXT("How many spans further ahead of him throw their colour on the street, too, 0 to 4, besides the nearest ones of palm.Strings.Lights."));
TAutoConsoleVariable<float> CVarStringDay(TEXT("palm.Strings.Day"), .2f, TEXT("The brightness of the bulbs and the arches in daylight, times this. 1 = lit by day, too, as they were."));

/** In centimetres. */
float FarOf(bool bOld) { return bOld ? 24000.f : FMath::Clamp(CVarStringFar.GetValueOnGameThread(), 50.f, 3000.f) * 100.f; }

// From further away a wire, a tube and at last a bulb is thinner than a dot of the picture: the wires broke up into dashes at fifty metres, the arches at a hundred. So all of
// it is made five times, wider and just so much fainter every time. Every width is about one dot of the picture, as it is before it is scaled up, at the far end of its reach;
// with one step less the wires over a street still fell into dashes from thirty metres on, others in every frame of a drive. Till: up to how many metres away, for the last one up to where they are seen at all. Tube, Drop, Post,
// Wire: half as wide, in centimetres. TubeLight, DropLight: how bright, against those near by.
struct FCopy { float Till; double Tube, Drop, Post, Wire; float TubeLight, DropLight; };
constexpr FCopy Copies[] = {{28.f, 3., 6.5, 5., 1.4, 1.f, 1.f}, {60.f, 3.4, 6.5, 5., 2.8, .9f, 1.f}, {110.f, 4.6, 6.5, 5., 4.3, .68f, 1.f}, {260.f, 8., 11., 8., 6.4, .43f, .50f}, {0.f, 20., 24., 0., 0., .17f, .115f}};
constexpr int32 CopyCount = UE_ARRAY_COUNT(Copies);

/** From where to where a copy is drawn, in centimetres. */
FVector2f Drawn(int32 Copy, float Far, bool bOld)
{
    if (bOld) return FVector2f(0.f, Far);
    return FVector2f(Copy > 0 ? Copies[Copy - 1].Till * 100.f : 0.f, Copy + 1 < CopyCount ? FMath::Min(Copies[Copy].Till * 100.f, Far) : Far);
}

/** With a metre of both where one takes over: the further one covers the nearer. */
void Range(UInstancedStaticMeshComponent& Many, int32 Copy, float Far, bool bOld)
{
    const FVector2f At = Drawn(Copy, Far, bOld);
    const int32 Till = FMath::RoundToInt32(At.Y);
    Many.SetCullDistances(Till - (At.Y == Far ? 2000 : 100), Till);
    Many.InstanceMinDrawDistance = FMath::Max(0, FMath::RoundToInt32(At.X) - 100);
}

/** The renderer multiplies those distances by this. */
float FarTimes()
{
    static const IConsoleVariable* const Times = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ViewDistanceScale"));
    return Times ? FMath::Max(.1f, Times->GetFloat()) : 1.f;
}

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

// A bulb from further away: two pyramids, for its corners are smaller than a dot.
void Gem(FPalmTiny& Shape, const FVector& At, double R, int32 Slot)
{
    const FVector Round[4] = {{R, 0., 0.}, {0., R, 0.}, {-R, 0., 0.}, {0., -R, 0.}};
    for (int32 I = 0; I < 4; ++I)
    {
        Shape.Tri(At + Round[I], At + Round[(I + 1) & 3], At + FVector(0., 0., R), Slot);
        Shape.Tri(At + Round[(I + 1) & 3], At + Round[I], At - FVector(0., 0., R), Slot);
    }
}

FVector Hung(const FVector& A, const FVector& B, double Sag, double T) { return FMath::Lerp(A, B, T) - FVector(0., 0., Sag * 4. * T * (1. - T)); }

void Cable(FPalmTiny& Shape, const FVector& A, const FVector& B, double Sag, int32 Slot, double Half)
{
    if (Half <= 0.) return;
    for (int32 I = 0; I < 10; ++I) Rod(Shape, Hung(A, B, Sag, I / 10.), Hung(A, B, Sag, (I + 1) / 10.), Half, Slot);
}

// It goes into the ground a little, for the pavement is not level.
void Post(FPalmTiny& Shape, const FVector& Top, int32 Slot, double Half)
{
    if (Half <= 0.) return;
    Rod(Shape, FVector(Top.X, Top.Y, -40.), Top + FVector(0., 0., 12.), Half, Slot);
    Shape.Box(FVector(Top.X, Top.Y, 12.), FVector(13., 13., 14.), Slot);
}

// Upright, around its own middle. Fine: the same belly with more corners, for from near by one saw eight.
void Lantern(FPalmTiny& Shape, const FVector& At, double Size, int32 Body, int32 Trim, bool bFine, bool bTassel)
{
    const int32 Sides = bFine ? 16 : 8, Rings = bFine ? 6 : 4;
    const double Wide[] = {.42, .86, 1., .86, .42}, Up[] = {-.72, -.42, 0., .42, .72};
    const auto P = [&](int32 Ring, int32 S)
    {
        const double A = 2. * UE_DOUBLE_PI * (S % Sides) / Sides, T = FMath::Lerp(-1.12, 1.12, double(Ring) / Rings);
        const double W = bFine ? FMath::Cos(T) : Wide[Ring], Z = bFine ? .8 * FMath::Sin(T) : Up[Ring];
        return At + FVector(FMath::Cos(A) * W, FMath::Sin(A) * W, Z) * Size;
    };
    for (int32 R = 0; R < Rings; ++R) for (int32 S = 0; S < Sides; ++S) Shape.Quad(P(R, S), P(R, S + 1), P(R + 1, S + 1), P(R + 1, S), Body);
    Shape.Box(At + FVector(0., 0., Size * .78), FVector(Size * .4, Size * .4, Size * .08), Trim);
    Shape.Box(At - FVector(0., 0., Size * .78), FVector(Size * .4, Size * .4, Size * .08), Trim);
    if (bTassel) Rod(Shape, At - FVector(0., 0., Size * .8), At - FVector(0., 0., Size * 1.6), 2.2, Trim);
}
}

void UPalmStreetStrings::OnWorldBeginPlay(UWorld& InWorld)
{
    Super::OnWorldBeginPlay(InWorld);
    After = FWorldDelegates::OnWorldPostActorTick.AddUObject(this, &UPalmStreetStrings::AfterCamera);
}

void UPalmStreetStrings::Deinitialize()
{
    FWorldDelegates::OnWorldPostActorTick.Remove(After);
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
    Parts.Reset();
    Lit.Reset();
    Best.Reset();
    Shown.Reset();
    Looked = FVector(1.e9);
    Seen = 0;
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
    const int32 Many = bOld ? 1 : CopyCount;
    if (Paints.Num() == 0)
    {
        const FLinearColor Tints[] = {{.025f, .025f, .03f}, {.42f, .28f, .05f}, {.75f, .05f, .10f}, {.02f, .38f, .42f}, {.85f, .42f, .03f}, {.62f, .60f, .55f}};
        for (const FLinearColor& Tint : Tints) Paints.Add(PalmTinyPaint(this, Tint, .6f));
        // The lanterns are wide enough for everywhere, and so all copies of them share a light.
        for (int32 C = 0; C < Many; ++C)
            for (int32 G = 0; G < Glows; ++G) Glow.Add(C > 0 && (G == Red || G == Gold) ? Glow[G].Get() : PalmTinyLight(this, FLinearColor::Black));
        Shown.Init(-1.f, Glow.Num());
        return false;
    }
    const int32 Copy = Meshes.Num() / Themes;
    const FCopy& Of = Copies[Copy];
    const bool bFine = Copy == 0 && !bOld, bFar = Of.Drop > 10.;
    const auto Paint = [this](int32 I) { return Paints[I].Get(); };
    const auto Light = [this, Copy](int32 I) { return static_cast<UMaterialInterface*>(Glow[Copy * Glows + I].Get()); };
    FPalmTiny Made;
    TArray<UMaterialInterface*, TInlineAllocator<8>> Slots;
    const FVector Near(0., -Reach, High), Far(0., Reach, High);
    const auto Lamp = [&](const FVector& At, double R) { if (bFar) Gem(Made, At, Of.Drop, 1); else Drop(Made, At, R, 1); };
    switch (Meshes.Num() % Themes)
    {
    case Bulbs:
    {
        // From this post to the one across, half a cell further, and back: the next cell goes on where this one ends.
        const FVector First(-Cell * .5, -Reach, High), Last(Cell * .5, -Reach, High);
        for (const FVector& End : {First, Last})
        {
            Cable(Made, End, Far, 95., 0, Of.Wire);
            for (int32 I = 1; I < 15; ++I) Lamp(Hung(End, Far, 95., I / 15.) - FVector(0., 0., 9.), 6.5);
        }
        Post(Made, First, 0, Of.Post);
        Post(Made, Last, 0, Of.Post);         // the next cell puts its first post in the same place
        Post(Made, Far, 0, Of.Post);
        Slots = {Paint(0), Light(Bulb)};
        break;
    }
    case Lanterns:
        Cable(Made, Near, Far, 80., 0, Of.Wire);
        for (int32 I = 1; I < 7; ++I)
        {
            const FVector At = Hung(Near, Far, 80., I / 7.) - FVector(0., 0., 62.);
            if (!bFar) Rod(Made, At, At + FVector(0., 0., 62.), Copy > 0 ? 1.5 : .8, 0);
            Lantern(Made, At, I & 1 ? 44. : 34., I & 1 ? 2 : 3, 1, bFine, !bFar);
        }
        for (const FVector& End : {Near, Far}) { Post(Made, End, 0, Of.Post); Lantern(Made, FVector(0., End.Y * .985, 330.), 24., 3, 1, bFine, !bFar); }
        Slots = {Paint(0), Paint(1), Light(Red), Light(Gold)};
        break;
    case Pennants:
    {
        const FVector First(-Cell * .5, -Reach, High), Last(Cell * .5, -Reach, High);
        for (const FVector& End : {First, Last})
        {
            Cable(Made, End, Far, 105., 0, Of.Wire);
            for (int32 I = 1; I < 30; ++I)
            {
                const FVector A = Hung(End, Far, 105., (I - .42) / 30.), B = Hung(End, Far, 105., (I + .42) / 30.);
                // Some are blown aside a little.
                Made.Tri(A, B, (A + B) * .5 + FVector(9. * FMath::Sin(I * 1.7), 5. * FMath::Sin(I * 2.9), -58.), 2 + I % 4);
                if (I % 5 == 0) Lamp(A - FVector(0., 0., 8.), 6.);
            }
        }
        Post(Made, First, 0, Of.Post);
        Post(Made, Last, 0, Of.Post);         // the next cell puts its first post in the same place
        Post(Made, Far, 0, Of.Post);
        Slots = {Paint(0), Light(Bulb), Paint(2), Paint(3), Paint(4), Paint(5)};
        break;
    }
    case Neon:
    {
        const auto Arch = [](double T, double In) { const double A = UE_DOUBLE_PI * T; return FVector(0., -FMath::Cos(A) * (Reach - In), 470. - In * .5 + FMath::Sin(A) * (250. - In * .5)); };
        // The outer tube is a pair, one behind the other for whoever looks down the street: from further away one will do, in the place of the frame. The two colours stay apart.
        const int32 Pieces = bFine ? 28 : 14;
        const double Inner = FMath::Max(34., Of.Tube * 2.5);
        for (int32 I = 0; I < Pieces; ++I)
        {
            const double A = double(I) / Pieces, B = double(I + 1) / Pieces;
            if (bFar) Rod(Made, Arch(A, 0.), Arch(B, 0.), Of.Tube, 1);
            else
            {
                Rod(Made, Arch(A, 0.), Arch(B, 0.), 7., 0);
                for (const double X : {-11., 11.}) Rod(Made, Arch(A, 0.) + FVector(X, 0., 0.), Arch(B, 0.) + FVector(X, 0., 0.), Of.Tube, 1);
            }
            Rod(Made, Arch(A, Inner), Arch(B, Inner), Of.Tube, 2);
        }
        for (const double Side : {-Reach, Reach})
        {
            Post(Made, FVector(0., Side, bFar ? 60. : 470.), 0, Of.Post);
            if (bFar) Rod(Made, FVector(0., Side, 80.), FVector(0., Side, 470.), Of.Tube, 1);
            else for (const double X : {-11., 11.}) Rod(Made, FVector(X, Side, 90.), FVector(X, Side, 470.), Of.Tube, 1);
        }
        // A star hangs in the middle, to be read from both sides.
        FVector Star[10];
        for (int32 I = 0; I < 10; ++I)
        {
            const double A = UE_DOUBLE_PI * I / 5., R = I & 1 ? 26. : 62.;
            Star[I] = FVector(0., FMath::Sin(A) * R, 585. + FMath::Cos(A) * R);
        }
        for (int32 I = 0; I < 10; ++I) Rod(Made, Star[I], Star[(I + 1) % 10], FMath::Min(Of.Tube, 10.), 2);
        if (!bFar) Rod(Made, FVector(0., 0., 640.), FVector(0., 0., 705.), Copy > 0 ? 1.8 : 1.2, 0);
        Slots = {Paint(0), Light(TubeA), Light(TubeB)};
        break;
    }
    default: return true;
    }
    Meshes.Add(Made.Make(this, Slots));
    PalmCity::Did(TEXT("street string"));
    return Meshes.Num() >= Themes * Many;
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

// One part a frame: near by the spans of a block that look alike, and for further away those of all blocks.
void UPalmStreetStrings::Hang()
{
    int32 Blocks = 0;
    for (const FSpan& Span : Spans) Blocks = FMath::Max(Blocks, Span.Block + 1);
    const int32 First = Blocks * 3, I = Next++, Beyond = I - First;
    if (Beyond >= (bOld ? 0 : (CopyCount - 1) * Themes * 3)) { Next = 0; Stage = EStage::Stands; return; }
    const int32 Copy = Beyond < 0 ? 0 : 1 + Beyond / (Themes * 3), Phase = (Beyond < 0 ? I : Beyond) % 3;
    TArray<FTransform> At;
    TArray<FVector> Where;
    ETheme Theme = Bulbs;
    for (const FSpan& Span : Spans)
    {
        if ((Copy == 0 ? Span.Block != I / 3 : Span.Theme != Beyond / 3 % Themes) || (Span.Theme == Neon ? Span.Phase : 0) != Phase) continue;
        Theme = Span.Theme;
        At.Add(Span.At);
        Where.Add(Span.At.TransformPosition(FVector(0., 0., LightsHigh)));
    }
    UStaticMesh* const Mesh = At.Num() ? Meshes[Copy * Themes + Theme].Get() : nullptr;
    UInstancedStaticMeshComponent* const Part = Mesh ? PalmTinyMany(Holder, Mesh, false, false) : nullptr;
    if (!Part) return;
    if (Theme == Neon) { Part->SetMaterial(1, Glow[Copy * Glows + TubeA + Phase]); Part->SetMaterial(2, Glow[Copy * Glows + TubeB + Phase]); }
    FarNow = FarOf(bOld);
    Range(*Part, Copy, FarNow, bOld);
    Part->AddInstances(At, false, true);
    Part->RegisterComponent();
    Parts.Add({Part, Copy, MoveTemp(Where)});
    if (Copy == 0) PalmCity::Did(TEXT("street string"), At.Num());
}

// The renderer leaves out every span that is out of a copy's reach. A part without any span in reach is switched off here, or it would still cost its draws.
void UPalmStreetStrings::Look(const FVector& Eye)
{
    Looked = Eye;
    TimesNow = bOld ? 1.f : FarTimes();
    Seen = 0;
    for (const FPart& Each : Parts)
    {
        UInstancedStaticMeshComponent* const Part = Each.Part.Get();
        if (!Part) continue;
        const bool bWas = Part->GetVisibleFlag();
        const FVector2f Is = Drawn(Each.Copy, FarNow, bOld);
        const double Room = bWas && !bOld ? 3000. : 2000., From = Is.X * TimesNow - Room, Till = Is.Y * TimesNow + Room;
        const bool bWant = Each.Where.ContainsByPredicate([&](const FVector& Where) { const double Off = bOld ? FVector::Dist2D(Where, Eye) : FVector::Dist(Where, Eye); return Off > From && Off < Till; });
        if (bWant != bWas && !bOld) Part->SetVisibility(bWant);
        if (bWant) Seen |= 1u << Each.Copy;
    }
}

// The camera finds its place after everybody's tick, and ours does nothing while the picture fades in. So this is asked by itself, or a street would be without its
// lights for a picture after every cut, and for as long as the picture fades in after a black one. The engine calls it in every frame but not in a pause; there Tick does.
void UPalmStreetStrings::AfterCamera(UWorld* World, ELevelTick TickType, float DeltaSeconds)
{
    if (World != GetWorld() || Stage != EStage::Stands || bOld) return;
    const APlayerController* const PC = World->GetFirstPlayerController();
    if (!PC || !PC->PlayerCameraManager) return;
    const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
    if (FVector::DistSquared(Eye, Looked) < FMath::Square(300.) && FarTimes() == TimesNow) return;
    const uint32 Was = Seen;
    Look(Eye);
    if (Seen & ~Was) Shine(World->GetTimeSeconds());
}

void UPalmStreetStrings::Shine(double Now)
{
    const uint32 Wanted = Shown[0] < 0.f ? ~0u : Seen;
    const float Dark = PalmCity::Dark(GetWorld());
    const bool bRaised = UPalmMapStage::DayRaised(GetWorld());
    const float Part = CVarStringBright.GetValueOnGameThread() * (bRaised ? .1f : FMath::Lerp(.55f, 1.f, Dark));
    // By day nobody has bulbs and tubes switched on. The lanterns stay: their paper has no other colour than its light.
    const float Thin = bOld || bRaised ? Part : Part * FMath::Lerp(FMath::Clamp(CVarStringDay.GetValueOnGameThread(), 0.f, 1.f), 1.f, FMath::Clamp(Dark / .12f, 0.f, 1.f));
    const FLinearColor Colours[3] = {{12.f, 6.6f, 2.5f}, {2.7f, .20f, .05f}, {3.1f, 1.45f, .22f}};
    const auto Set = [&](int32 I, const FLinearColor& Colour, float Level)
    {
        if (FMath::Abs(Level - Shown[I]) < .012f || !Glow[I]) return;
        Shown[I] = Level;
        Glow[I]->SetVectorParameterValue(TEXT("Glow"), Colour * Level);
    };
    for (const int32 I : {Red, Gold}) Set(I, Colours[I], Part);
    for (int32 C = 0; C < Glow.Num() / Glows; ++C)
    {
        if (!(Wanted >> C & 1)) continue;
        const int32 First = C * Glows;
        const float Tubes = Thin * Copies[C].TubeLight;
        Set(First + Bulb, Colours[Bulb], Thin * Copies[C].DropLight);
        for (int32 P = 0; P < 3; ++P)
        {
            // The light runs from arch to arch; the inner tube follows half a step behind.
            const auto Wave = [&](double Shift) { return .32f + .95f * FMath::Square(FMath::Max(0.f, float(FMath::Cos((Now * .85 - (P + Shift) / 3.) * 2. * UE_DOUBLE_PI)))); };
            Set(First + TubeA + P, FLinearColor(9.f, .75f, 4.2f), Tubes * Wave(0.));
            Set(First + TubeB + P, FLinearColor(.45f, 5.6f, 8.f), Tubes * Wave(1.5));
        }
    }
}

void UPalmStreetStrings::Lights(float DeltaSeconds, double Now)
{
    const APlayerController* const PC = GetWorld()->GetFirstPlayerController();
    if (!PC || !PC->PlayerCameraManager || Spans.Num() == 0) return;
    const int32 Nearest = FMath::Clamp(CVarStringLights.GetValueOnGameThread(), 0, 4);
    const int32 Many = Nearest + (bOld || Nearest == 0 ? 0 : FMath::Clamp(CVarStringAhead.GetValueOnGameThread(), 0, 4));
    if (Now >= ChooseAt)
    {
        ChooseAt = Now + .25;
        Best.Reset();
        if (Many > 0 && !UPalmMapStage::DayRaised(GetWorld()) && PalmCity::Dark(GetWorld()) > .1f)
        {
            const FVector Eye = PC->PlayerCameraManager->GetCameraLocation(), Ahead = PC->PlayerCameraManager->GetCameraRotation().Vector().GetSafeNormal2D() * Cell;
            for (int32 Turn = 0; Turn < Many; ++Turn)
            {
                // The nearest ones, and then one after the other down the street he looks along: there the arches shone over a black road.
                const FVector Near = Eye + Ahead * (Turn < Nearest ? 1. : Turn + 1.);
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
        bOld = CVarStringFar.GetValueOnGameThread() <= 0.f;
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
    if (World->IsPaused()) AfterCamera(World, LEVELTICK_All, 0.f);      // the title page is a pause, and the menu may show another view than the last picture
    if (Stage == EStage::Nothing || !PalmMap::Of(World).bLanes || !Black.Look(World)) return;
    if (Stage != EStage::Waits && !IsValid(Holder)) { Clear(); return; }
    if (Stage != EStage::Waits && bOld != (CVarStringFar.GetValueOnGameThread() <= 0.f)) { Clear(); Began = 0.; return; }        // other shapes: all of it goes up again
    const double Now = World->GetTimeSeconds();
    if (Stage == EStage::Stands)
    {
        if (Black.bNow || World->IsPaused()) return;
        if (const float Far = FarOf(bOld); Far != FarNow)
        {
            FarNow = Far;
            Looked = FVector(1.e9);
            for (const FPart& Each : Parts)
                if (UInstancedStaticMeshComponent* const Part = Each.Part.Get()) Range(*Part, Each.Copy, FarNow, bOld);
        }
        const APlayerController* const PC = World->GetFirstPlayerController();
        if (Now >= ShineAt && PC && PC->PlayerCameraManager)
        {
            // By the sea nobody sees them, and in the distance the light runs as well in fewer steps.
            if (bOld) Look(PC->PlayerCameraManager->GetCameraLocation());
            ShineAt = Now + (Seen & 7 ? 1. / 20. : Seen ? 1. / 8. : 1.);
            if (Seen || (!bOld && Shown[0] < 0.f)) Shine(Now);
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
    UE_LOG(LogTemp, Display, TEXT("PALM_STRINGS done bulbs=%d lanterns=%d pennants=%d neon=%d refused=%d missing=%d ms=%.0f parts=%d far_m=%.0f old=%d"),
        Of[Bulbs], Of[Lanterns], Of[Pennants], Of[Neon], Refused, Missing, Seconds * 1000., Parts.Num(), FarNow / 100.f, bOld ? 1 : 0);
}
