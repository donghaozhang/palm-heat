#include "PalmSkyTraffic.h"

#include "PalmCityState.h"
#include "PalmMap.h"
#include "PalmMapBeachTraffic.h"
#include "PalmTiny.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
TAutoConsoleVariable<int32> CVarSky(TEXT("palm.SkyTraffic"), 1, TEXT("1 = a plane with a banner, an airship, search lights at night and an airliner high up. 0 = an empty sky."));
TAutoConsoleVariable<float> CVarBeams(TEXT("palm.SkyTraffic.Beams"), .09f, TEXT("How bright the search lights are at night. 0 = none."));

TAutoConsoleVariable<int32> CVarSkyEarly(TEXT("palm.SkyTraffic.Early"), 1, TEXT("1 = the airship is in its place before the picture has faded in. 0 = it is put there when the picture is there in full."));
TAutoConsoleVariable<float> CVarSkyFar(TEXT("palm.SkyTraffic.Far"), 2400.f,
    TEXT("From how many metres away the plane comes and how far it goes. It grows out of nothing there, the airliner's lamps and the search lights come and go softly, too, and the airship's red lamps are small. 0 = as before: the plane was suddenly there at 480 metres."));

// Lines of one picture: the banners first, then the two sides of the airship.
struct FWords { const TCHAR* Text; FLinearColor Ink, Paper; };
const FWords Lines[] = {
    {TEXT("SUNSET DISCO   FREE ENTRY TILL TEN"), {.78f, .02f, .10f}, {.86f, .84f, .78f}},
    {TEXT("COLD COCONUTS   PIER NINE"), {.01f, .22f, .30f}, {.90f, .72f, .20f}},
    {TEXT("MARRY ME CARMEN"), {.86f, .84f, .80f}, {.70f, .03f, .16f}},
    {TEXT("PALM HEAT NIGHTS"), {1.f, .30f, .55f}, {.015f, .01f, .035f}},
    {TEXT("NEON COAST RADIO"), {.20f, .90f, 1.f}, {.015f, .01f, .035f}}};
constexpr int32 LineCount = UE_ARRAY_COUNT(Lines);

constexpr double ClothLong = 4200., ClothHigh = 525., Tow = 1100.;          // cm
constexpr double PlaneSpeed = 2700., PlaneHigh = 6200., PlaneRun = 48000.;
constexpr double ShipLong = 3300., ShipWide = 800.;                         // half its length, and its radius
constexpr double ShipSpeed = 900., ShipHigh = 11500.;
constexpr double JetSpeed = 9000., JetHigh = 60000., JetRun = 190000.;

bool Soft() { return CVarSkyFar.GetValueOnGameThread() > 0.f; }
/** How far away the plane comes and goes, and how long the way of the airliner is, in centimetres. */
double PlaneFar() { return Soft() ? FMath::Clamp(double(CVarSkyFar.GetValueOnGameThread()), 480., 6000.) * 100. : PlaneRun; }
double JetLong() { return Soft() ? JetRun * 2.2 : JetRun; }

void Rod(FPalmTiny& Shape, const FVector& A, const FVector& B, double Half, int32 Slot)
{
    const FVector Way = (B - A).GetSafeNormal();
    const FVector Side = ((FMath::Abs(Way.Z) > .9 ? FVector::ForwardVector : FVector::UpVector) ^ Way).GetSafeNormal() * Half, Up = (Way ^ Side).GetSafeNormal() * Half;
    const FVector Round[4] = {Side + Up, Up - Side, -Side - Up, Side - Up};
    for (int32 I = 0; I < 4; ++I) Shape.Quad(A + Round[I], B + Round[I], B + Round[(I + 1) & 3], A + Round[(I + 1) & 3], Slot);
}

// It flies towards +X; its hook is at the tail.
FPalmTiny PlaneShape()
{
    FPalmTiny S;
    const FPalmTiny::FRing Body[] = {{-430.f, 40.f, 6.f, 14.f}, {-250.f, 26.f, 26.f, 36.f}, {-60.f, 12.f, 48.f, 62.f}, {120.f, 6.f, 50.f, 62.f}, {260.f, -6.f, 44.f, 46.f}, {330.f, -8.f, 24.f, 26.f}};
    S.Loft(Body, 10, 0);
    S.Box(FVector(60., 0., 78.), FVector(78., 560., 9.), 1);
    S.Box(FVector(60., 0., 88.), FVector(20., 520., 2.), 0);
    S.Box(FVector(130., 0., 48.), FVector(38., 40., 24.), 2);
    S.Box(FVector(-390., 0., 52.), FVector(42., 170., 6.), 1);
    S.Quad(FVector(-300., 0., 60.), FVector(-400., 0., 190.), FVector(-460., 0., 190.), FVector(-440., 0., 50.), 0);
    for (const double Side : {-1., 1.})
    {
        Rod(S, FVector(60., Side * 40., -30.), FVector(60., Side * 300., 74.), 5., 2);
        Rod(S, FVector(110., Side * 36., -40.), FVector(120., Side * 105., -118.), 6., 2);
        S.Box(FVector(120., Side * 112., -122.), FVector(24., 8., 24.), 2);
    }
    return S;
}

double ShipRadius(double X) { return ShipWide * FMath::Pow(FMath::Max(0., 1. - FMath::Square(X / ShipLong)), .6); }

FPalmTiny ShipShape()
{
    FPalmTiny S;
    TArray<FPalmTiny::FRing> Rings;
    for (int32 I = 0; I <= 16; ++I)
    {
        const double X = -ShipLong * FMath::Cos(UE_DOUBLE_PI * I / 16.) * .998, R = ShipRadius(X);
        Rings.Add({float(X), 0.f, float(R), float(R)});
    }
    S.Loft(Rings, 20, 0);
    for (int32 I = 0; I < 4; ++I)
    {
        const double A = UE_DOUBLE_PI * (.25 + .5 * I);
        const FVector Out(0., FMath::Sin(A), FMath::Cos(A));
        S.Quad(FVector(-3150., 0., 0.) + Out * 240., FVector(-3080., 0., 0.) + Out * 1010., FVector(-2650., 0., 0.) + Out * 1010., FVector(-2150., 0., 0.) + Out * 600., 1);
    }
    S.Box(FVector(250., 0., -ShipWide - 90.), FVector(420., 115., 120.), 1);
    S.Box(FVector(250., 0., -ShipWide - 70.), FVector(380., 118., 34.), 2);     // its windows
    for (const double Side : {-1., 1.}) S.Box(FVector(-150., Side * 210., -ShipWide - 90.), FVector(120., 45., 45.), 1);
    return S;
}

// The words on its sides, a little outside of the skin, below the widest place so that they are read from the street.
FPalmTiny ShipWords()
{
    FPalmTiny S;
    constexpr int32 Long = 16, High = 5;
    for (int32 Side = 0; Side < 2; ++Side)
    {
        const double Sign = Side ? 1. : -1.;
        const auto P = [&](double U, double V)
        {
            // Who sees the +Y side has +X on the right, and the other way about.
            const double X = (U - .5) * 4300. * Sign, R = ShipRadius(X) + 28., A = FMath::DegreesToRadians(76. + V * 38.);
            return FVector(X, Sign * FMath::Sin(A) * R, FMath::Cos(A) * R);
        };
        for (int32 I = 0; I < Long; ++I)
            for (int32 J = 0; J < High; ++J)
            {
                const double U0 = double(I) / Long, U1 = double(I + 1) / Long, V0 = double(J) / High, V1 = double(J + 1) / High;
                S.Quad(P(U0, V0), P(U1, V0), P(U1, V1), P(U0, V1), 0);
                for (int32 T = S.Tris.Num() - 2; T < S.Tris.Num(); ++T)
                    for (FVector2f& Uv : S.Tris[T].Uv) Uv = FVector2f(float(FMath::Lerp(U0, U1, double(Uv.X))), float((3 + Side + FMath::Lerp(V0, V1, double(Uv.Y))) / LineCount));
            }
    }
    return S;
}

// A piece of the banner from its front edge, the origin, back along -X. It reads from both sides: two cloths, a hand apart.
FPalmTiny ClothShape(int32 Line, int32 Joint, int32 Joints)
{
    FPalmTiny S;
    const double Long = ClothLong / Joints, Half = ClothHigh * .5;
    for (int32 Side = 0; Side < 2; ++Side)
    {
        // Seen from +Y the plane flies to the right, so the banner's end is on the left and the words begin there; from -Y they begin at the plane.
        const double Y = Side ? 7. : -7., Left = Side ? -Long : 0., Right = Side ? 0. : -Long;
        const double U0 = double(Side ? Joints - 1 - Joint : Joint) / Joints, U1 = U0 + 1. / Joints;
        S.Quad(FVector(Left, Y, Half), FVector(Right, Y, Half), FVector(Right, Y, -Half), FVector(Left, Y, -Half), 0);
        for (int32 T = S.Tris.Num() - 2; T < S.Tris.Num(); ++T)
            for (FVector2f& Uv : S.Tris[T].Uv) Uv = FVector2f(float(FMath::Lerp(U0, U1, double(Uv.X))), (Line + Uv.Y) / LineCount);
    }
    return S;
}

bool EyeOf(const UWorld* World, FVector& At, FVector& Way)
{
    const APlayerController* const PC = World ? World->GetFirstPlayerController() : nullptr;
    if (!PC || !PC->PlayerCameraManager) return false;
    At = PC->PlayerCameraManager->GetCameraLocation();
    Way = PC->PlayerCameraManager->GetCameraRotation().Vector();
    return true;
}

void Face(UStaticMeshComponent* Part, const FVector& At, const FVector& Eye, double Size)
{
    if (Part) Part->SetWorldTransform(FTransform((Eye - At).ToOrientationQuat(), At, FVector(1., Size, Size)));
}

void Show(USceneComponent* Part, bool bShow)
{
    if (Part && Part->GetVisibleFlag() != bShow) Part->SetVisibility(bShow, true);
}
}

void UPalmSkyTraffic::Deinitialize()
{
    Holder = nullptr;       // it goes with the world
    Clear();
    Super::Deinitialize();
}

void UPalmSkyTraffic::Clear()
{
    if (IsValid(Holder)) Holder->Destroy();
    Holder = nullptr;
    Kept.Reset();
    PlaneRoot = ShipRoot = nullptr;
    Screw = JetSteady = JetBlinks = nullptr;
    Cloth.Reset();
    ShipLamps.Reset();
    Words = ClothPaint = nullptr;
    Card = nullptr;
    BeamPaint = nullptr;
    Lights.Reset();
    Paper = FPalmPaper();
    Stage = EStage::Waits;
    Began = PlaneStart = JetStart = -1.;
    WordsShown = ClothShown = BeamShown = -1.f;
    Step = 0;
    bMiddle = false;
}

UStaticMeshComponent* UPalmSkyTraffic::Hang(USceneComponent* On, UStaticMesh* Mesh, const FVector& At)
{
    if (!Mesh || !On) return nullptr;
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
    Part->SetupAttachment(On);
    Part->SetRelativeLocation(At);
    Part->SetVisibility(false);
    Part->RegisterComponent();
    return Part;
}

UMaterialInstanceDynamic* UPalmSkyTraffic::Halo(const FLinearColor& Tint, float Glow)
{
    UMaterialInterface* const Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/BlastFx/Materials/M_PalmGlow.M_PalmGlow"));
    UMaterialInstanceDynamic* const Made = Base ? UMaterialInstanceDynamic::Create(Base, this) : nullptr;
    if (!Made) return nullptr;
    Made->SetVectorParameterValue(TEXT("Tint"), Tint);
    Made->SetScalarParameterValue(TEXT("Glow"), Glow);
    Kept.Add(Made);
    return Made;
}

bool UPalmSkyTraffic::Build()
{
    const auto Paint = [this](const FLinearColor& Tint, float Rough) { UMaterialInterface* const Made = PalmTinyPaint(this, Tint, Rough); Kept.Add(Made); return Made; };
    const auto Keep = [this](UStaticMesh* Mesh) { Kept.Add(Mesh); return Mesh; };
    const auto Root = [this]()
    {
        USceneComponent* const Made = NewObject<USceneComponent>(Holder, NAME_None, RF_Transient);
        Holder->AddInstanceComponent(Made);
        Made->SetMobility(EComponentMobility::Movable);
        Made->SetupAttachment(Holder->GetRootComponent());
        Made->SetVisibility(false);
        Made->RegisterComponent();
        return Made;
    };
    PalmCity::Did(TEXT("sky traffic"));
    const int32 Now = Step++;
    if (Now == 0)
    {
        PlaneRoot = Root();
        Hang(PlaneRoot, Keep(PlaneShape().Make(this, {Paint({.62f, .05f, .03f}, .35f), Paint({.75f, .73f, .68f}, .4f), Paint({.03f, .035f, .04f}, .3f)})));
        FPalmTiny Blades;
        Blades.Box(FVector(0., 0., 0.), FVector(3., 95., 7.), 0);
        Blades.Box(FVector(6., 0., 0.), FVector(10., 9., 9.), 1);
        Screw = Hang(PlaneRoot, Keep(Blades.Make(this, {Paint({.10f, .09f, .08f}, .4f), Paint({.75f, .73f, .68f}, .3f)})), FVector(338., 0., -8.));
        FPalmTiny Line;
        Rod(Line, FVector(-430., 0., 30.), FVector(-430. - Tow, 0., 0.), 2., 0);
        Rod(Line, FVector(-430. - Tow, 0., -ClothHigh * .5), FVector(-430. - Tow, 0., ClothHigh * .5), 5., 0);
        Hang(PlaneRoot, Keep(Line.Make(this, {Paint({.05f, .05f, .05f}, .6f)})));
        return false;
    }
    if (Now <= Banners * Joints)
    {
        const int32 Line = (Now - 1) / Joints, Joint = (Now - 1) % Joints;
        Cloth.Add(ClothPaint ? Hang(PlaneRoot, Keep(ClothShape(Line, Joint, Joints).Make(this, {ClothPaint.Get()}))) : nullptr);
        return false;
    }
    switch (Now - Banners * Joints)
    {
    case 1:
    {
        ShipRoot = Root();
        UMaterialInstanceDynamic* const Cabin = PalmTinyLight(this, FLinearColor(3.2f, 2.1f, .9f));
        Kept.Add(Cabin);
        Hang(ShipRoot, Keep(ShipShape().Make(this, {Paint({.34f, .36f, .44f}, .45f), Paint({.55f, .08f, .16f}, .45f), Cabin})));
        return false;
    }
    case 2:
        if (Words) Hang(ShipRoot, Keep(ShipWords().Make(this, {Words.Get()})));
        return false;
    case 3:
    {
        // A card that looks along its own +X, one metre wide.
        FPalmTiny Flat;
        Flat.Quad(FVector(0., 50., 50.), FVector(0., -50., 50.), FVector(0., -50., -50.), FVector(0., 50., -50.), 0);
        UMaterialInstanceDynamic* const Red = Halo({1.f, .05f, .02f}, 14.f);
        UMaterialInstanceDynamic* const White = Halo({1.f, .92f, .75f}, 9.f);
        BeamPaint = Halo({.62f, .74f, 1.f}, 0.f);
        Card = Flat.Make(this, {Red});
        if (!Card || !Red || !White || !BeamPaint) return false;
        for (int32 I = 0; I < 3; ++I) ShipLamps.Add(Hang(Holder->GetRootComponent(), Card));
        JetSteady = Hang(Holder->GetRootComponent(), Card);
        if (JetSteady) JetSteady->SetMaterial(0, White);
        JetBlinks = Hang(Holder->GetRootComponent(), Card);
        return false;
    }
    default: break;
    }
    // Two lamps behind the houses of every other crossing of the road by the sea, a block apart: from one roof they look like a pair of ears.
    if (Card && BeamPaint)
    {
        double Sea = -1.e9;
        for (int32 J = 0; ; ++J) { const FVector At = PalmBeachTraffic::JunctionCentre(J); if (At.X > 1.e8) break; Sea = FMath::Max(Sea, At.X); }
        int32 Many = 0;
        for (int32 J = 0; Lights.Num() < 8; ++J)
        {
            const FVector At = PalmBeachTraffic::JunctionCentre(J);
            if (At.X > 1.e8) break;
            if (At.X < Sea - 4000. || Many++ % 2) continue;
            for (int32 I = 0; I < 2; ++I)
            {
                UStaticMeshComponent* const Part = Hang(Holder->GetRootComponent(), Card);
                if (!Part) continue;
                Part->SetMaterial(0, BeamPaint);
                Part->TranslucencySortPriority = -10;
                Lights.Add({Part, FVector(At.X - 7000., At.Y + 2600. + I * 7600., PalmBeachTraffic::RoadZ() + 1500.), J * 2.3 + I * 1.9});
            }
        }
    }
    return true;
}

// Along the beach, past the point Cross of its line after so many seconds.
void UPalmSkyTraffic::SendPlane(double Now, const FVector& Eye, double Cross, double After)
{
    PlaneWay = Dice.FRand() < .5f ? 1. : -1.;
    const double Out = Dice.FRandRange(9000.f, 13000.f);
    PlaneFrom = FVector(Eye.X + Out, Cross - PlaneWay * PlaneSpeed * After, PalmBeachTraffic::RoadZ() + PlaneHigh + Dice.FRandRange(-600.f, 900.f));
    PlaneStart = Now;
    PlaneGone = 0.;
    PlaneNext = 1.e12;
    Banner = (Banner + 1) % Banners;
    for (int32 I = 0; I < Cloth.Num(); ++I) if (Cloth[I]) Cloth[I]->SetVisibility(I / Joints == Banner);
    if (PlaneRoot) for (USceneComponent* Part : PlaneRoot->GetAttachChildren()) if (Part && !Cloth.Contains(Part)) Part->SetVisibility(true);
    UE_LOG(LogTemp, Display, TEXT("PALM_SKY pass kind=plane banner=%d from=(%.0f,%.0f) way=%.0f"), Banner, PlaneFrom.X, PlaneFrom.Y, PlaneWay);
    Plane(Now, 0.f, Eye);           // to its place at once, or it would be seen for a frame where the last one ended
}

void UPalmSkyTraffic::Plane(double Now, float Dt, const FVector& Eye)
{
    if (!PlaneRoot) return;
    if (PlaneStart < 0.)
    {
        if (Now < PlaneNext) return;
        if (PalmCity::Dark(GetWorld()) < .6f) SendPlane(Now, Eye, Eye.Y, PlaneFar() / PlaneSpeed); else PlaneNext = Now + 20.;
        return;
    }
    // Far away it flies up to four times as fast, or it would be a minute and a half on its way: where it comes towards him nobody can tell.
    const bool bSoft = Soft();
    const double Run = PlaneFar(), Off = FMath::Abs(PlaneFrom.Y + PlaneWay * PlaneGone - Eye.Y);
    PlaneGone = bSoft ? PlaneGone + Dt * PlaneSpeed * FMath::Clamp(Off / 60000., 1., 4.) : (Now - PlaneStart) * PlaneSpeed;
    const FVector At = PlaneFrom + FVector(0., PlaneWay * PlaneGone, 90. * FMath::Sin(Now * .45));
    if ((At.Y - Eye.Y) * PlaneWay > Run + ClothLong || PlaneGone > Run * 5.)
    {
        PlaneStart = -1.;
        PlaneNext = Now + (bSoft ? Dice.FRandRange(20.f, 50.f) : Dice.FRandRange(45.f, 90.f));
        for (USceneComponent* Part : PlaneRoot->GetAttachChildren()) if (Part) Part->SetVisibility(false);
        return;
    }
    PlaneRoot->SetWorldLocationAndRotation(At, FRotator(1.5 * FMath::Sin(Now * .45 + 1.2), PlaneWay * 90., 2.5 * FMath::Sin(Now * .7)));
    // The first and the last fifth of its way it is smaller than it should be, down to nothing.
    const double Grown = bSoft && Run > PlaneRun ? FMath::Clamp((Run + ClothLong - Off) / (Run * .2), .01, 1.) : 1.;
    if (FMath::Abs(PlaneRoot->GetRelativeScale3D().X - Grown) > .004) PlaneRoot->SetRelativeScale3D(FVector(Grown));
    if (Grown < 1. && Dt > 0.f) return;         // nobody sees the cloth wave there; it is laid out once, when the plane is sent
    if (Screw) Screw->SetRelativeRotation(FRotator(0., 0., FMath::Fmod(Now * 2900., 360.)));
    // The cloth: every piece hangs on the end of the one before, and the wave runs back along it and grows.
    FVector Hook(-430. - Tow, 0., 0.);
    const double Long = ClothLong / Joints;
    for (int32 J = 0; J < Joints; ++J)
    {
        const double Swing = (2. + J * 1.1) * FMath::Sin(Now * 4.2 - J * 1.05), Nod = (.6 + J * .35) * FMath::Sin(Now * 2.9 - J * .8);
        const FRotator Turn(Nod, Swing, 0.);
        if (const int32 I = Banner * Joints + J; Cloth.IsValidIndex(I) && Cloth[I]) Cloth[I]->SetRelativeLocationAndRotation(Hook, Turn);
        Hook -= Turn.Vector() * Long;
    }
}

// A long loop over the beach and the houses, so that it is often to be seen at the end of the street.
FVector UPalmSkyTraffic::ShipAt(double Turn) const
{
    return Middle + FVector(5000. + 17000. * FMath::Cos(Turn), 42000. * FMath::Sin(Turn), ShipHigh + 700. * FMath::Sin(Turn * 2.));
}

void UPalmSkyTraffic::Ship(double Now, float Dt, const FVector& Eye)
{
    if (!ShipRoot) return;
    const FVector Here(Eye.X, Eye.Y, PalmBeachTraffic::RoadZ());
    if (!bMiddle || FVector::DistSquared2D(Middle, Here) > FMath::Square(120000.))
    {
        bMiddle = true;
        Middle = Here;
        ShipTurn = -1.2;
        for (USceneComponent* Part : ShipRoot->GetAttachChildren()) if (Part) Part->SetVisibility(true);
        UE_LOG(LogTemp, Display, TEXT("PALM_SKY pass kind=ship at=(%.0f,%.0f)"), Here.X, Here.Y);
    }
    Middle = FMath::VInterpConstantTo(Middle, Here, Dt, 500.);
    const FVector Ahead = ShipAt(ShipTurn + .01) - ShipAt(ShipTurn - .01);
    ShipTurn = FMath::Fmod(ShipTurn + Dt * ShipSpeed * .02 / FMath::Max(Ahead.Size(), 1.), 2. * UE_DOUBLE_PI);
    const FVector At = ShipAt(ShipTurn);
    const FQuat Turn = FRotator(1.2 * FMath::Sin(Now * .21), Ahead.Rotation().Yaw, 1.5 * FMath::Sin(Now * .17)).Quaternion();
    ShipRoot->SetWorldLocationAndRotation(At, Turn);
    const FVector Lamps[3] = {{ShipLong + 30., 0., 0.}, {-2700., 0., 1040.}, {250., 0., -ShipWide - 240.}};
    // They were three balls of fire, each a quarter as long as the ship, that were there and gone. Lamps are small, and glow up and die down in a third of a second.
    const bool bSoft = Soft();
    const double Beat = FMath::Fmod(Now, 1.3), Size = bSoft ? 3.6 * FMath::Max(.05, FMath::Sin(UE_DOUBLE_PI * Beat / .36)) : 9.;
    const bool bOn = Beat < (bSoft ? .36 : .22) && !UPalmMapStage::DayRaised(GetWorld());
    for (int32 I = 0; I < ShipLamps.Num(); ++I)
    {
        Show(ShipLamps[I], bOn);
        if (bOn) Face(ShipLamps[I], At + Turn.RotateVector(Lamps[I]), Eye, Size);
    }
}

void UPalmSkyTraffic::Jet(double Now, const FVector& Eye)
{
    if (!JetSteady || !JetBlinks) return;
    if (JetStart < 0.)
    {
        if (Now < JetNext) return;
        JetStart = Now;
        const FVector Side = FRotator(0., Dice.FRandRange(-35.f, 35.f), 0.).Vector() * (Dice.FRand() < .5f ? 1. : -1.);
        JetWay = Side;
        JetFrom = FVector(Eye.X, Eye.Y + Dice.FRandRange(-70000.f, 70000.f), JetHigh) - Side * JetLong() * .5;
    }
    const double Gone = (Now - JetStart) * JetSpeed, Left = JetLong() - Gone;
    const bool bOver = Left < 0.;
    const double Grown = Soft() ? FMath::Clamp(FMath::Min(Gone, Left) / 60000., .01, 1.) : 1.;
    const bool bNight = PalmCity::Dark(GetWorld()) > .35f;
    const FVector At = JetFrom + JetWay * Gone;
    Show(JetSteady, !bOver && bNight);
    const bool bFlash = !bOver && bNight && FMath::Fmod(Now, 1.) < .12;
    Show(JetBlinks, bFlash);
    if (bOver) { JetStart = -1.; JetNext = Now + Dice.FRandRange(25.f, 70.f); return; }
    if (!bNight) return;
    Face(JetSteady, At, Eye, 26. * Grown);
    if (bFlash) Face(JetBlinks, At - JetWay * 2500., Eye, 40. * Grown);
}

void UPalmSkyTraffic::Beams(double Now, const FVector& Eye)
{
    // They need a dark sky, and rain clouds swallow half of them.
    const FPalmCityState& Sky = PalmCity::Now(GetWorld());
    const float Want = CVarBeams.GetValueOnGameThread() * FMath::GetMappedRangeValueClamped(FVector2f(.4f, .9f), FVector2f(0.f, 1.f), PalmCity::Dark(GetWorld())) * (1.f - .5f * Sky.Cloud);
    if (BeamPaint && FMath::Abs(Want - BeamShown) > .002f) { BeamShown = Want; BeamPaint->SetScalarParameterValue(TEXT("Glow"), Want); }
    for (const FBeam& Beam : Lights)
    {
        UStaticMeshComponent* const Part = Beam.Part.Get();
        if (!Part) continue;
        const double Far = FVector::DistSquared2D(Beam.Foot, Eye);
        const bool bShow = Want > .002f && Far < FMath::Square(110000.) && Far > FMath::Square(5000.);
        Show(Part, bShow);
        if (!bShow) continue;
        const double T = Now * .13 + Beam.Shift;
        const FVector Way = FVector(.55 * FMath::Sin(T) + .12 * FMath::Sin(T * 2.7), .62 * FMath::Cos(T * .83), 1.).GetSafeNormal();
        // The card's own up runs along the beam, and it turns about it towards the eye. The glow is brightest in the card's middle, so that is at the lamp.
        const FQuat Turn = FRotationMatrix::MakeFromZX(Way, Eye - Beam.Foot).ToQuat();
        // Whoever comes near its foot, or goes far away, sees it get thinner: it used to be gone all at once.
        const double Wide = Soft() ? FMath::SmoothStep(5000., 13000., FMath::Sqrt(Far)) * (1. - FMath::SmoothStep(85000., 110000., FMath::Sqrt(Far))) : 1.;
        Part->SetWorldTransform(FTransform(Turn, Beam.Foot, FVector(1., 12. * FMath::Max(Wide, .01), 700.)));
    }
}

bool UPalmSkyTraffic::Raise()
{
    switch (Stage)
    {
    case EStage::Waits:
    {
        Holder = PalmTinyHolder(*GetWorld());
        if (!Holder) { Stage = EStage::Nothing; break; }
        TArray<FPalmPaperLine> Text;
        for (const FWords& Each : Lines) Text.Add({Each.Text, Each.Ink, Each.Paper});
        PalmCity::Did(TEXT("sky words"));
        Stage = Paper.Draw(*GetWorld(), Text, FIntPoint(1024, 128)) ? EStage::Writes : EStage::Builds;
        break;
    }
    case EStage::Writes:
        if (!Paper.IsReady()) return true;
        if (UTexture2D* const Picture = Paper.Finish())
        {
            Kept.Add(Picture);
            Words = FPalmPaper::Skin(this, Picture, 1.f);
            ClothPaint = FPalmPaper::Skin(this, Picture, 1.f);
        }
        Stage = EStage::Builds;
        break;
    case EStage::Builds:
        if (!Build()) break;
        Stage = EStage::Flies;
        PlaneNext = GetWorld()->GetTimeSeconds() + 6.;
        JetNext = PlaneNext + 6.;
        UE_LOG(LogTemp, Display, TEXT("PALM_SKY ready words=%d cloth=%d lamps=%d beams=%d"), Words ? 1 : 0, Cloth.Num(), ShipLamps.Num(), Lights.Num());
        break;
    default:
        break;
    }
    return Stage == EStage::Flies || Stage == EStage::Nothing;
}

void UPalmSkyTraffic::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UWorld* const World = GetWorld();
    if (!CVarSky.GetValueOnGameThread())
    {
        if (Stage != EStage::Waits && Stage != EStage::Nothing) Clear();
        return;
    }
    if (Stage == EStage::Nothing || !PalmMap::Of(World).bLanes) return;
    // Nothing is built while the picture fades in. But what is up already takes its place in the first of it: the airship used to spring up in the sky when the fade was over.
    const bool bEarly = Stage == EStage::Flies && CVarSkyEarly.GetValueOnGameThread() != 0;
    if (!Black.Look(World) && !bEarly) return;
    if (Stage != EStage::Waits && !IsValid(Holder)) { Clear(); return; }
    const double Now = World->GetTimeSeconds();
    if (Stage != EStage::Flies)
    {
        if (Stage == EStage::Waits && !Black.bNow)
        {
            if (Began < 0.) Began = Now;
            if (Now < Began + 5.) return;       // after the streets, which draw words, too
        }
        Black.Build([this]() { return Raise(); });
        return;
    }
    if (Black.bNow) { if (PlaneStart < 0.) PlaneNext = Now + 6.; if (JetStart < 0.) JetNext = Now + 12.; }        // counted from when he can see them
    if (Black.bNow || (World->IsPaused() && (bMiddle || !bEarly))) return;
    FVector Eye, Way;
    if (!EyeOf(World, Eye, Way)) return;
    // The words of the airship are lit from within at night. The banner is cloth: that paint knows no light, so it is told how much of it there is.
    const bool bDay = UPalmMapStage::DayRaised(World);
    const float Dark = PalmCity::Dark(World);
    const auto Tint = [](UMaterialInterface* On, float Glow, float& Was)
    {
        UMaterialInstanceDynamic* const Skin = Cast<UMaterialInstanceDynamic>(On);
        if (!Skin || FMath::Abs(Glow - Was) < .01f) return;
        Was = Glow;
        Skin->SetVectorParameterValue(TEXT("TintColorAndOpacity"), FLinearColor(Glow, Glow, Glow, 1.f));
    };
    Tint(Words, bDay ? 1.2f : FMath::Lerp(.8f, 3.2f, Dark), WordsShown);
    Tint(ClothPaint, bDay ? 1.2f : FMath::GetMappedRangeValueClamped(FVector2f(.25f, .85f), FVector2f(.8f, .07f), Dark), ClothShown);
    Plane(Now, DeltaSeconds, Eye);
    Ship(Now, DeltaSeconds, Eye);
    Jet(Now, Eye);
    Beams(Now, Eye);
}

void UPalmSkyTraffic::Try(const FString& What)
{
    FVector Eye, Way;
    if (Stage != EStage::Flies || !EyeOf(GetWorld(), Eye, Way)) { UE_LOG(LogTemp, Display, TEXT("PALM_SKY try: not ready")); return; }
    const double Now = GetWorld()->GetTimeSeconds();
    if (What.StartsWith(TEXT("p")))
    {
        // Its line lies on the side of the sea. Where he looks inland or along the street it passes at the far end of the view.
        const double Cross = Way.X > .25 ? Eye.Y + FMath::Clamp(Way.Y / Way.X, -2.5, 2.5) * 11000. : Eye.Y + (Way.Y < 0. ? -26000. : 26000.);
        SendPlane(Now, Eye, Cross, 5.5);
    }
    else if (What.StartsWith(TEXT("s")))
    {
        Middle = FVector(Eye.X, Eye.Y, PalmBeachTraffic::RoadZ());
        const FVector Flat = Way.GetSafeNormal2D();
        double Best = -2.;
        for (double Turn = 0.; Turn < 2. * UE_DOUBLE_PI; Turn += .02)
            if (const double Fits = (ShipAt(Turn) - Eye).GetSafeNormal2D() | Flat; Fits > Best) { Best = Fits; ShipTurn = Turn; }
        ShipTurn -= .06;
        UE_LOG(LogTemp, Display, TEXT("PALM_SKY pass kind=ship at=(%.0f,%.0f)"), ShipAt(ShipTurn).X, ShipAt(ShipTurn).Y);
    }
    else { JetStart = -1.; JetNext = 0.; }
}

static FAutoConsoleCommandWithWorldAndArgs GPalmSkyTryCommand(TEXT("palm.SkyTraffic.Try"),
    TEXT("plane, ship or jet: brings it before the camera within a few seconds, for a look at it."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        if (UPalmSkyTraffic* const Sky = World ? World->GetSubsystem<UPalmSkyTraffic>() : nullptr) Sky->Try(Args.Num() ? Args[0].ToLower() : FString(TEXT("plane")));
    }));
