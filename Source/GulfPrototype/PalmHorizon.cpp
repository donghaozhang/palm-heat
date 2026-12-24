#include "PalmHorizon.h"

#include "PalmCityState.h"
#include "PalmMap.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
TAutoConsoleVariable<int32> CVarHorizon(TEXT("palm.Horizon"), 1, TEXT("1 = boats, buoys and a cruise ship on the water, with their lights at night. 0 = an empty sea."));

struct FShore { double X = 0., Z = 0.; };
FShore Shore()
{
    FShore At;
#define PALM_DRESS_SHORE(Edge, Level) At.X = Edge; At.Z = Level;
#include "PalmMapBeach_Dress.inl"
    return At;
}

constexpr int32 CountOf[] = {6, 4, 1, 5};           // sails, motor boats, the cruise ship, buoys
constexpr double Step15 = 1. / 15.;
const FLinearColor LampColours[] = {{1.f, .93f, .80f}, {1.f, .62f, .25f}, {1.f, .05f, .03f}, {.05f, 1.f, .25f}, {1.f, .08f, .04f}};
constexpr float LampPower[] = {9.f, 6.f, 9.f, 7.f, 14.f};

// All shapes go towards +X; the water is at zero. They are seen from hundreds of metres, so what is thin is made thicker than it is.
FPalmTiny SailBoat()
{
    FPalmTiny S;
    const FPalmTiny::FRing Hull[] = {{-460.f, 40.f, 110.f, 70.f}, {-200.f, 20.f, 165.f, 95.f}, {150.f, 20.f, 150.f, 95.f}, {400.f, 45.f, 70.f, 75.f}, {540.f, 75.f, 8.f, 35.f}};
    S.Loft(Hull, 8, 0);
    S.Box(FVector(-60., 0., 145.), FVector(170., 90., 40.), 0);
    S.Box(FVector(60., 0., 760.), FVector(9., 9., 660.), 1);
    S.Box(FVector(-180., 0., 230.), FVector(240., 8., 8.), 1);
    // The two sails, each in strips that belly out to one side.
    constexpr int32 Strips = 5;
    const auto Main = [](double T, double Back) { return FVector(45. - 450. * (1. - T) * Back, 95. * FMath::Sin(UE_DOUBLE_PI * Back * .8) * (1. - T * .7), 250. + 1130. * T); };
    const auto Jib = [](double T, double Back) { return FVector(FMath::Lerp(520., 70., T) - 400. * (1. - T) * Back, 110. * FMath::Sin(UE_DOUBLE_PI * Back) * (1. - T), 150. + 1050. * T); };
    for (int32 I = 0; I < Strips; ++I)
    {
        const double A = double(I) / Strips, B = double(I + 1) / Strips;
        for (int32 J = 0; J < 3; ++J)
        {
            const double U = J / 3., V = (J + 1) / 3.;
            S.Quad(Main(B, U), Main(B, V), Main(A, V), Main(A, U), 2);
            S.Quad(Jib(B, U), Jib(B, V), Jib(A, V), Jib(A, U), 3);
        }
    }
    return S;
}

FPalmTiny MotorBoat()
{
    FPalmTiny S;
    const FPalmTiny::FRing Hull[] = {{-700.f, 60.f, 200.f, 100.f}, {-200.f, 60.f, 215.f, 110.f}, {300.f, 80.f, 170.f, 115.f}, {620.f, 125.f, 70.f, 80.f}, {780.f, 165.f, 8.f, 30.f}};
    S.Loft(Hull, 8, 0);
    S.Box(FVector(-120., 0., 225.), FVector(330., 150., 75.), 0);
    S.Box(FVector(-110., 0., 240.), FVector(336., 154., 28.), 2);
    S.Box(FVector(-200., 0., 380.), FVector(190., 135., 14.), 0);
    for (const double Side : {-1., 1.}) S.Box(FVector(-340., Side * 115., 340.), FVector(9., 9., 45.), 1);
    S.Box(FVector(-240., 0., 470.), FVector(9., 9., 90.), 1);
    // What it leaves behind on the water.
    // The water behind it: a churned strip that closes, and two lines that spread. All three break up towards the end.
    constexpr int32 Pieces = 11;
    for (int32 I = 0; I < Pieces; ++I)
    {
        const double From = double(I) / Pieces, To = From + (1. - .5 * From) / Pieces, Odd = .7 + .6 * FMath::Frac(FMath::Sin(I * 12.9898) * 437.5 + 437.5);
        const double X = -690. - 3000. * From, Next = -690. - 3000. * To, Z = 8. - 4. * From;
        const double Churn = FMath::Lerp(105., 35., From) * Odd, Line = FMath::Lerp(40., 62., From) * (1.7 - Odd);
        S.Quad(FVector(X, -Churn, Z), FVector(X, Churn, Z), FVector(Next, Churn * .85, Z), FVector(Next, -Churn * .85, Z), 3);
        for (const double Side : {-1., 1.})
        {
            const double A = Side * (130. + 640. * From), B = Side * (130. + 640. * To), W = Side * Line;
            S.Quad(FVector(X, A, Z), FVector(X, A + W, Z), FVector(Next, B + W, Z), FVector(Next, B, Z), 3);
        }
    }
    return S;
}

constexpr double LinerLong = 11000., LinerWide = 1500.;       // half of each
FPalmTiny LinerShape()
{
    FPalmTiny S;
    const FPalmTiny::FRing Hull[] = {{-11000.f, 700.f, 1150.f, 900.f}, {-10000.f, 600.f, 1450.f, 1000.f}, {6000.f, 600.f, 1500.f, 1000.f}, {9000.f, 750.f, 1000.f, 1000.f}, {11600.f, 1100.f, 60.f, 700.f}};
    S.Loft(Hull, 10, 0);
    for (int32 I = 0; I < 6; ++I)
    {
        const double Back = -9600. + I * 330., Front = 7400. - I * 620., Z = 1800. + I * 330.;
        S.Box(FVector((Back + Front) * .5, 0., Z), FVector((Front - Back) * .5, 1400. - I * 60., 150.), 0);
        S.Box(FVector((Back + Front) * .5, 0., Z + 10.), FVector((Front - Back) * .5 - 120., 1412. - I * 60., 60.), 2);
    }
    for (int32 I = 0; I < 4; ++I) S.Quad(FVector(-5200. + I * 40., I < 2 ? -420. : 420., 5000.), FVector(-5900., I < 2 ? -420. : 420., 5000.), FVector(-5500., I < 2 ? -480. : 480., 3600.), FVector(-4300., I < 2 ? -480. : 480., 3600.), 3);
    S.Box(FVector(-5250., 0., 4300.), FVector(600., 430., 700.), 3);
    S.Box(FVector(3200., 0., 4100.), FVector(60., 60., 700.), 1);
    return S;
}

FPalmTiny BuoyShape()
{
    FPalmTiny S;
    S.Box(FVector(0., 0., 20.), FVector(95., 95., 45.), 0);
    for (int32 I = 0; I < 4; ++I)
    {
        const double X = I & 1 ? 1. : -1., Y = I & 2 ? 1. : -1.;
        const FVector A(X * 80., Y * 80., 60.), B(X * 22., Y * 22., 330.), W(14., 0., 0.);
        S.Quad(B - W, B + W, A + W, A - W, 0);
    }
    S.Box(FVector(0., 0., 210.), FVector(48., 48., 60.), 0);
    return S;
}

FPalmTiny Lights(int32 Kind)
{
    FPalmTiny S;
    const auto Lamp = [&S](const FVector& At, double Half, int32 Slot) { S.Box(At, FVector(Half), Slot); };
    if (Kind == 0)
    {
        Lamp(FVector(60., 0., 1440.), 28., 0);
        Lamp(FVector(430., 85., 130.), 20., 2);
        Lamp(FVector(430., -85., 130.), 20., 3);
        S.Box(FVector(-60., 0., 150.), FVector(120., 94., 14.), 1);         // the cabin's windows
        // Small lamps up and down the rigging: a night sail with guests.
        for (int32 I = 1; I < 8; ++I) { const double T = I / 8.; Lamp(FMath::Lerp(FVector(520., 0., 150.), FVector(60., 0., 1400.), T), 11., 1); Lamp(FMath::Lerp(FVector(-440., 0., 150.), FVector(60., 0., 1400.), T), 11., 1); }
    }
    else if (Kind == 1)
    {
        Lamp(FVector(-240., 0., 580.), 28., 0);
        Lamp(FVector(560., 100., 210.), 20., 2);
        Lamp(FVector(560., -100., 210.), 20., 3);
        S.Box(FVector(-110., 0., 240.), FVector(300., 158., 20.), 1);
    }
    else if (Kind == 2)
    {
        // Its decks: windows in short pieces with a dark one here and there.
        FRandomStream Dice(1986);
        for (int32 I = 0; I < 6; ++I)
        {
            const double Back = -9300. + I * 330., Front = 7100. - I * 620., Z = 1810. + I * 330., Wide = 1424. - I * 60.;
            for (double X = Back; X < Front; X += 420.)
            {
                if (Dice.FRand() < .16f) continue;
                S.Box(FVector(X + 170., 0., Z), FVector(Dice.FRandRange(110.f, 185.f), Wide, 48.), Dice.FRand() < .25f ? 0 : 1);
            }
        }
        for (int32 I = 0; I <= 22; ++I)
        {
            const double T = I / 22.;
            const FVector Mast(3200., 0., 4850.);
            Lamp(FMath::Lerp(FVector(10800., 0., 1900.), Mast, T) - FVector(0., 0., 500. * FMath::Sin(UE_DOUBLE_PI * T)), 60., 0);
            Lamp(FMath::Lerp(Mast, FVector(-9500., 0., 3400.), T) - FVector(0., 0., 260. * FMath::Sin(UE_DOUBLE_PI * T)), 60., 0);
        }
        S.Box(FVector(-5250., 0., 4850.), FVector(560., 440., 40.), 2);
        Lamp(FVector(3200., 0., 4950.), 90., 2);
    }
    else Lamp(FVector(0., 0., 365.), 34., 4);
    return S;
}
}

void UPalmHorizon::Deinitialize()
{
    Holder = nullptr;       // it goes with the world
    Clear();
    Super::Deinitialize();
}

void UPalmHorizon::Clear()
{
    if (IsValid(Holder)) Holder->Destroy();
    Holder = nullptr;
    Kept.Reset();
    Lamps.Reset();
    for (FPalmSwarm& Part : Parts) Part = FPalmSwarm();
    for (TArray<FBoat>& Kind : Boats) Kind.Reset();
    Began = -1.;
    MoveAt = 0.;
    LampShown = BlinkShown = -1.f;
    Step = 0;
    bReady = bFailed = false;
}

// A step a frame: the paints, then a shape each.
bool UPalmHorizon::Build()
{
    const FShore Edge = Shore();
    const double Sea = FMath::Sign(Edge.X);
    if (Sea == 0.) { bFailed = true; UE_LOG(LogTemp, Display, TEXT("PALM_HORIZON no table")); return false; }
    PalmCity::Did(TEXT("horizon"));
    const int32 Now = Step++;
    if (Now == 0)
    {
        Holder = PalmTinyHolder(*GetWorld());
        bFailed = !Holder;
        for (const FLinearColor& Colour : LampColours) Lamps.Add(PalmTinyLight(this, Colour * .001f));
        return false;
    }
    if (Now <= PartCount)
    {
        const int32 Part = Now - 1;
        const auto Paint = [this](const FLinearColor& Tint, float Rough) { UMaterialInterface* const Made = PalmTinyPaint(this, Tint, Rough); Kept.Add(Made); return Made; };
        const FLinearColor White(.80f, .79f, .75f), Glass(.03f, .05f, .07f), Wood(.24f, .14f, .07f);
        FPalmTiny Shape;
        TArray<UMaterialInterface*, TInlineAllocator<5>> Slots;
        switch (Part)
        {
        case Sail: Shape = SailBoat(); Slots = {Paint(White, .4f), Paint(Wood, .6f), Paint({.86f, .84f, .78f}, .9f), Paint({.80f, .16f, .10f}, .9f)}; break;
        case Motor: Shape = MotorBoat(); Slots = {Paint(White, .3f), Paint({.5f, .5f, .5f}, .3f), Paint(Glass, .15f), Paint({.55f, .62f, .64f}, .95f)}; break;
        case Liner: Shape = LinerShape(); Slots = {Paint(White, .5f), Paint({.5f, .5f, .5f}, .5f), Paint(Glass, .2f), Paint({.62f, .07f, .10f}, .5f)}; break;
        case Buoy: Shape = BuoyShape(); Slots = {Paint({.65f, .05f, .03f}, .6f)}; break;
        default: Shape = Lights(Part - SailLamps); for (UMaterialInstanceDynamic* const Lamp : Lamps) Slots.Add(Lamp); break;
        }
        UStaticMesh* const Mesh = Shape.Make(this, Slots);
        Kept.Add(Mesh);
        const FVector Where(Edge.X + Sea * 30000., 0., Edge.Z);
        if (!Parts[Part].Start(Holder, Mesh, CountOf[Part % 4], false, Where)) { bFailed = true; return false; }
        if (Part >= SailLamps) Parts[Part].Show(false);
        return false;
    }
    FRandomStream Dice(1987);
    // Loops along the shore, the sails nearest; the motor boats go farther out and faster.
    for (int32 I = 0; I < CountOf[Sail]; ++I)
    {
        FBoat& Boat = Boats[Sail].AddDefaulted_GetRef();
        Boat.Half = FVector2D(Dice.FRandRange(1500.f, 3200.f), Dice.FRandRange(7000.f, 11000.f));
        Boat.Centre = FVector2D(Edge.X + Sea * (11500. + 4200. * (I % 3) + Boat.Half.X), -27000. + 11500. * I + Dice.FRandRange(-2500.f, 2500.f));
        Boat.Rate = Dice.FRandRange(110.f, 210.f) / Boat.Half.Y * (I & 1 ? 1. : -1.);
        Boat.Size = Dice.FRandRange(.9f, 1.3f);
    }
    for (int32 I = 0; I < CountOf[Motor]; ++I)
    {
        FBoat& Boat = Boats[Motor].AddDefaulted_GetRef();
        Boat.Half = FVector2D(Dice.FRandRange(5000.f, 8000.f), Dice.FRandRange(20000.f, 30000.f));
        Boat.Centre = FVector2D(Edge.X + Sea * (27000. + 7000. * I + Boat.Half.X), -14000. + 9000. * I);
        Boat.Rate = Dice.FRandRange(500.f, 900.f) / Boat.Half.Y * (I & 1 ? 1. : -1.);
        Boat.Size = Dice.FRandRange(1.f, 1.35f);
    }
    {
        FBoat& Boat = Boats[Liner].AddDefaulted_GetRef();
        Boat.Half = FVector2D(14000., 90000.);
        Boat.Centre = FVector2D(Edge.X + Sea * 134000., 0.);
        Boat.Rate = 330. / Boat.Half.Y;
        Boat.Phase = UE_DOUBLE_PI * 1.05;
    }
    for (int32 Kind = 0; Kind < 2; ++Kind) for (FBoat& Boat : Boats[Kind]) Boat.Phase = Dice.FRandRange(0.f, 6.28f);
    // The buoys mark a way out, two and two, and stay.
    for (int32 I = 0; I < CountOf[Buoy]; ++I)
    {
        const FTransform At(FRotator(0., 20. * I, 0.), FVector(Edge.X + Sea * (8500. + 5200. * (I / 2)), 9000. + (I & 1 ? 2600. : 0.), Edge.Z), FVector(1.25));
        Parts[Buoy].At[I] = Parts[BuoyLamps].At[I] = At;
    }
    Parts[Buoy].Flush();
    Parts[BuoyLamps].Flush();
    UE_LOG(LogTemp, Display, TEXT("PALM_HORIZON ready boats=%d buoys=%d"), CountOf[Sail] + CountOf[Motor] + CountOf[Liner], CountOf[Buoy]);
    return true;
}

void UPalmHorizon::Move(double Now)
{
    const FShore Edge = Shore();
    const float Wind = FMath::Clamp(PalmCity::Now(GetWorld()).Wet, 0.f, 1.f);
    for (int32 Kind = 0; Kind < 3; ++Kind)
    {
        // Small ones roll and heave; what is as long as a street does not.
        const double Rough = Kind == Liner ? 0. : 1. + 1.2 * Wind;
        for (int32 I = 0; I < Boats[Kind].Num(); ++I)
        {
            const FBoat& Boat = Boats[Kind][I];
            const double A = Boat.Phase + Boat.Rate * Now, S = FMath::Sin(A), C = FMath::Cos(A), Way = Boat.Rate < 0. ? -1. : 1., Own = I * 1.9 + Kind;
            const FVector At(Boat.Centre.X + Boat.Half.X * C, Boat.Centre.Y + Boat.Half.Y * S, Edge.Z + Rough * 11. * FMath::Sin(Now * .9 + Own));
            const double Yaw = FMath::RadiansToDegrees(FMath::Atan2(Boat.Half.Y * C * Way, -Boat.Half.X * S * Way));
            const FRotator Turn(Rough * 1.4 * FMath::Sin(Now * 1.05 + Own * 1.3) + (Kind == Motor ? 2.5 : 0.), Yaw, Rough * 2.6 * FMath::Sin(Now * .75 + Own * .7) + (Kind == Sail ? 6. : 0.));
            Parts[Kind].At[I] = Parts[Kind + SailLamps].At[I] = FTransform(Turn, At, FVector(Boat.Size));
        }
        Parts[Kind].Flush();
        if (LampShown > 0.f) Parts[Kind + SailLamps].Flush();
    }
}

void UPalmHorizon::Glow(double Now)
{
    const float Dark = FMath::SmoothStep(.25f, .75f, PalmCity::Dark(GetWorld()));
    if (const float Want = FMath::RoundToFloat(Dark * 20.f) / 20.f; Want != LampShown)
    {
        LampShown = Want;
        for (int32 I = SailLamps; I < PartCount; ++I) Parts[I].Show(Want > 0.f);
        for (int32 I = 0; I < 4; ++I) if (Lamps[I]) Lamps[I]->SetVectorParameterValue(TEXT("Glow"), LampColours[I] * (LampPower[I] * Want));
        BlinkShown = -1.f;
    }
    if (LampShown <= 0.f) return;
    const float Blink = FMath::Frac(Now / 2.8) < .22 ? 1.f : .02f;
    if (Blink == BlinkShown) return;
    BlinkShown = Blink;
    if (Lamps[4]) Lamps[4]->SetVectorParameterValue(TEXT("Glow"), LampColours[4] * (LampPower[4] * LampShown * Blink));
}

void UPalmHorizon::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UWorld* const World = GetWorld();
    if (!CVarHorizon.GetValueOnGameThread())
    {
        if (Holder || bFailed) Clear();
        return;
    }
    if (bFailed || !PalmMap::Of(World).bLanes || !Black.Look(World)) return;
    const double Now = World->GetTimeSeconds();
    if (!bReady)
    {
        if (!Black.bNow && Began < 0.) Began = Now;
        if (!Black.bNow && Now < Began + 9.) return;
        bReady = Black.Build([this]() { return Build() || bFailed; }) && !bFailed;
        return;
    }
    if (Black.bNow || World->IsPaused()) return;
    if (!IsValid(Holder)) { Clear(); return; }
    // So far away fifteen times a second is as good as every frame.
    if (Now < MoveAt) return;
    MoveAt = Now + Step15;
    Glow(Now);
    Move(Now);
}
