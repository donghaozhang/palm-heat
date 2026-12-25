#include "PalmStreetAir.h"

#include "PalmCityState.h"
#include "PalmMap.h"
#include "PalmMapBeachTraffic.h"
#include "PalmPoliceHeli.h"
#include "PalmRoster.h"
#include "PalmThin.h"
#include "PalmVehicle.h"
#include "PHConv.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
TAutoConsoleVariable<int32> CVarAir(TEXT("palm.StreetAir"), 1, TEXT("1 = paper and leaves that the wind and the cars move, and steam from a few covers in the road. 0 = none."));
TAutoConsoleVariable<int32> CVarPaper(TEXT("palm.StreetAir.Paper"), 1, TEXT("1 = newspapers and leaflets have print, light comes through them, they rock down instead of turning over and keep out of the camera; the leaves are bits of palm frond; the steam is thinner at night, so that the lamps do not turn it into yellow smoke. 0 = plain coloured sheets and thick steam."));
TAutoConsoleVariable<int32> CVarSteam(TEXT("palm.StreetAir.Steam"), 1, TEXT("0 = the covers in the road do not steam."));

constexpr int32 CountOf[] = {16, 10, 10, 18};       // newspaper, two kinds of leaflet, dry leaves of the palms
constexpr double Far = 3800., NearGround = 1.6;
constexpr double PuffLife = 4.2;

FPalmTiny Sheet(double Long, double Wide, double Curl, int32 Strips)
{
    FPalmTiny Shape;
    const auto P = [&](int32 I, double Side) { const double T = double(I) / Strips * 2. - 1.; return FVector(T * Long * .5, Side * Wide * .5, Curl * T * T + Curl * .35 * FMath::Sin(T * 5. + Side)); };
    for (int32 I = 0; I < Strips; ++I) Shape.Quad(P(I, -1.), P(I + 1, -1.), P(I + 1, 1.), P(I, 1.), 0);
    return Shape;
}
// A sheet with print on both sides, as it lies after some hours in the street. Its lines are pieces of their own, for the paint of what there are many of has no picture.
FPalmTiny Printed(double Long, double Wide, double Bumps, bool bNews)
{
    FPalmTiny Shape;
    const int32 Nx = bNews ? 8 : 5, Ny = bNews ? 5 : 3;
    const auto Knot = [&](int32 I, int32 J)
    {
        const double X = (double(I) / Nx - .5) * Long, Y = (double(J) / Ny - .5) * Wide, T = X / Long * 2.;
        return FVector(X, Y, .8 + Bumps * (.8 * T * T + .30 * FMath::Sin(T * 5. + Y * .2) + .25 * FMath::Sin(X * .31 - Y * .27 + .6)));
    };
    for (int32 I = 0; I < Nx; ++I) for (int32 J = 0; J < Ny; ++J) Shape.Quad(Knot(I, J), Knot(I + 1, J), Knot(I + 1, J + 1), Knot(I, J + 1), 0);
    // From -1 at the head of the page to 1 at its foot, and the same from its left to its right. It is cut where the sheet bends, or the sheet would come through.
    const auto Ink = [&](double X0, double Y0, double X1, double Y1, int32 Slot)
    {
        const double A0 = (X0 + 1.) * .5 * Nx, A1 = (X1 + 1.) * .5 * Nx, B0 = (Y0 + 1.) * .5 * Ny, B1 = (Y1 + 1.) * .5 * Ny;
        for (int32 I = FMath::FloorToInt32(A0); I < FMath::CeilToInt32(A1); ++I)
            for (int32 J = FMath::FloorToInt32(B0); J < FMath::CeilToInt32(B1); ++J)
            {
                const FVector C[4] = {Knot(I, J), Knot(I + 1, J), Knot(I + 1, J + 1), Knot(I, J + 1)};
                const auto On = [&](double A, double B) { return FMath::Lerp(FMath::Lerp(C[0], C[1], A), FMath::Lerp(C[3], C[2], A), B); };
                const double Al = FMath::Max(A0 - I, 0.), Ah = FMath::Min(A1 - I, 1.), Bl = FMath::Max(B0 - J, 0.), Bh = FMath::Min(B1 - J, 1.);
                if (Ah - Al < .02 || Bh - Bl < .02) continue;
                for (const FVector& Over : {FVector(0., 0., .2), FVector(0., 0., -.2)}) Shape.Quad(On(Al, Bl) + Over, On(Ah, Bl) + Over, On(Ah, Bh) + Over, On(Al, Bh) + Over, Slot);
            }
    };
    if (!bNews)
    {
        Ink(-.84, -.82, -.44, .82, 2);
        Ink(-.30, -.80, -.14, .62, 1);
        for (int32 I = 0; I < 5; ++I) Ink(.04 + I * .17, -.80, .11 + I * .17, I == 4 ? -.1 : I % 2 ? .78 : .60, 1);
        return Shape;
    }
    Ink(-.92, -.88, -.76, .88, 1);
    Ink(-.70, -.88, -.61, .40, 1);
    Ink(-.54, -.88, .02, .22, 2);
    const double Left[] = {-.88, -.28, .32};
    for (int32 Column = 0; Column < 3; ++Column)
        for (int32 I = 0; I < 11; ++I)
        {
            const double At = -.54 + I * .135;
            if (Column < 2 && At < .06) continue;           // there is the photograph
            Ink(At, Left[Column], At + .06, Left[Column] + (I % 5 == 4 ? .30 : .54), 1);
        }
    return Shape;
}
// The tip of a dry frond: its rib, and leaflets that hang from it, some of them gone.
FPalmTiny Frond()
{
    FPalmTiny Shape;
    const auto Rib = [](double T) { return FVector(-24. + 48. * T, 3. * FMath::Sin(T * 2.6), 1.2 + 4.5 * FMath::Sin(T * UE_DOUBLE_PI)); };
    for (int32 I = 0; I < 5; ++I)
    {
        const double A = I / 5., B = (I + 1) / 5.;
        const FVector Wa(0., .75 * (1. - A * .7), 0.), Wb(0., .75 * (1. - B * .7), 0.);
        Shape.Quad(Rib(A) - Wa, Rib(B) - Wb, Rib(B) + Wb, Rib(A) + Wa, 1);
    }
    for (int32 I = 0; I < 9; ++I)
        for (const double Side : {-1., 1.})
        {
            if ((I * 5 + (Side > 0. ? 2 : 0)) % 7 == 3) continue;
            const double T = .12 + I * .10, Long = 15. * (1. - FMath::Abs(T - .45) * .9) * (.8 + .2 * FMath::Sin(I * 2.3 + Side));
            const FVector From = Rib(T), Way = FVector(.72, Side * .66, 0.), Across(-Way.Y * .8, Way.X * .8, 0.);
            const FVector Mid = From + Way * Long * .5 + FVector(0., 0., 1.1), Tip = From + Way * Long + FVector(0., 0., -1.6 - .5 * (I % 3));
            Shape.Tri(From, Mid + Across, Mid - Across, 0);
            Shape.Tri(Mid + Across, Tip, Mid - Across, 0);
        }
    return Shape;
}
// A long blade with a fold down its middle.
FPalmTiny Leaf()
{
    FPalmTiny Shape;
    const double X[] = {-38., -14., 12., 40.}, W[] = {1., 6.5, 5.5, .4}, Z[] = {1., 5., 6., 0.};
    for (int32 I = 0; I < 3; ++I)
        for (const double Side : {-1., 1.})
            Shape.Quad(FVector(X[I], 0., Z[I]), FVector(X[I + 1], 0., Z[I + 1]), FVector(X[I + 1], Side * W[I + 1], Z[I + 1] - W[I + 1] * .5), FVector(X[I], Side * W[I], Z[I] - W[I] * .5), 0);
    return Shape;
}
FPalmTiny Cover()
{
    FPalmTiny Shape;
    constexpr int32 Sides = 14;
    const auto P = [](int32 S, double R, double Z) { const double A = 2. * UE_DOUBLE_PI * (S % Sides) / Sides; return FVector(FMath::Cos(A) * R, FMath::Sin(A) * R, Z); };
    for (int32 S = 0; S < Sides; ++S)
    {
        Shape.Tri(FVector(0., 0., .9), P(S, 30., .9), P(S + 1, 30., .9), 0);
        Shape.Quad(P(S, 30., 1.2), P(S + 1, 30., 1.2), P(S + 1, 36., .2), P(S, 36., .2), 1);
    }
    for (int32 I = -2; I <= 2; ++I) Shape.Box(FVector(I * 10., 0., 1.), FVector(1.6, 24. - FMath::Abs(I) * 5., .5), 1);
    return Shape;
}
bool EyeOf(const UWorld* World, FVector& At, FVector& Ahead)
{
    const APlayerController* const PC = World ? World->GetFirstPlayerController() : nullptr;
    if (!PC || !PC->PlayerCameraManager) return false;
    At = PC->PlayerCameraManager->GetCameraLocation();
    Ahead = PC->PlayerCameraManager->GetCameraRotation().Vector().GetSafeNormal2D();
    if (Ahead.IsZero()) Ahead = FVector::ForwardVector;
    return true;
}
}

void UPalmStreetAir::Deinitialize()
{
    Holder = nullptr;       // it goes with the world
    Clear();
    Super::Deinitialize();
}

void UPalmStreetAir::Clear()
{
    if (IsValid(Holder)) Holder->Destroy();
    Holder = nullptr;
    Kept.Reset();
    Cloud = nullptr;
    Covers = nullptr;
    Scraps.Reset();
    Vents.Reset();
    CloudAt.Reset();
    for (FPalmSwarm& Swarm : Swarms) Swarm = FPalmSwarm();
    for (FPlume& Each : Plume) Each = FPlume();
    Began = -1.;
    StirAt = ChooseAt = GustUntil = 0.;
    Step = HomeNext = FloorNext = 0;
    bReady = bFailed = bSteams = false;
}

bool UPalmStreetAir::Build()
{
    UWorld* const World = GetWorld();
    const auto Paint = [this](const FLinearColor& Tint, float Rough) { UMaterialInterface* const Made = PalmTinyPaint(this, Tint, Rough); Kept.Add(Made); return Made; };
    const FVector Below(0., 0., PalmBeachTraffic::RoadZ() - 200.);
    PalmCity::Did(TEXT("street air"));
    const int32 Now = Step++;
    if (Now == 0)
    {
        Holder = PalmTinyHolder(*World);
        bFailed = !Holder;
        bCrumpled = CVarPaper.GetValueOnGameThread() != 0;
        return false;
    }
    if (Now <= Kinds)
    {
        const int32 K = Now - 1;
        const FLinearColor Tints[Kinds] = {{.52f, .50f, .44f}, {.75f, .16f, .34f}, {.10f, .50f, .55f}, {.30f, .20f, .08f}};
        UStaticMesh* Mesh = nullptr;
        if (bCrumpled)
        {
            // Faded by the sun, and much smaller than the others: about as large as a shoe is long.
            const FLinearColor Worn[Kinds] = {{.44f, .42f, .36f}, {.46f, .33f, .30f}, {.40f, .41f, .30f}, {.27f, .19f, .09f}};
            const FPalmTiny Shape = K == 0 ? Printed(31., 22., 2.6, true) : K == 3 ? Frond() : Printed(16., 11., 1.5, false);
            const FLinearColor Second = K == 3 ? FLinearColor(.33f, .26f, .15f) : FLinearColor(.07f, .07f, .075f), Third = K == 1 ? FLinearColor(.36f, .10f, .12f) : K == 2 ? FLinearColor(.10f, .20f, .26f) : FLinearColor(.19f, .19f, .18f);
            Mesh = PalmThin(this, Shape, {Paint(Worn[K], .85f), Paint(Second, .8f), Paint(Third, .8f)}, 1.f, K == 3 ? 0.f : .28f);
        }
        else Mesh = (K == 0 ? Sheet(40., 30., 3.5, 4) : K == 3 ? Leaf() : Sheet(21., 15., 2.2, 3)).Make(this, {Paint(Tints[K], .85f)});
        Kept.Add(Mesh);
        if (!Swarms[K].Start(Holder, Mesh, CountOf[K], false, Below)) { bFailed = true; return false; }
        if (UInstancedStaticMeshComponent* const Part = Swarms[K].Part.Get()) Part->SetCullDistances(4500, 5000);
        for (int32 I = 0; I < CountOf[K]; ++I)
        {
            FScrap& Scrap = Scraps.AddDefaulted_GetRef();
            Scrap.Size = Dice.FRandRange(.8f, 1.2f);
            Scrap.Light = K == 0 ? Dice.FRandRange(.6f, 1.f) : Dice.FRandRange(.8f, 1.25f);
        }
        return false;
    }
    // The covers: a third of the roads that leave a crossing have one, left of the wheels.
    for (int32 Id = 0; Id < PalmBeachTraffic::LaneCount(); ++Id)
    {
        if ((uint32(Id) * 2654435761u >> 16) % 3 != 0) continue;
        const ph::traffic::GraphLane& Lane = PalmBeachTraffic::Lane(Id);
        const FVector A = PH::ToUE(Lane.a), B = PH::ToUE(Lane.b);
        const FVector Way = (B - A).GetSafeNormal2D();
        if (FVector::Dist2D(A, B) < 4000.) continue;
        FVector At = A + Way * 2200. + FVector(Way.Y, -Way.X, 0.) * 100.;
        double Z = 0.;
        At.Z = PalmBeachTraffic::RoadZ();
        if (!Ground(At, Z)) continue;
        At.Z = Z;
        Vents.Add(At);
    }
    if (Vents.Num())
    {
        UStaticMesh* const Lid = Cover().Make(this, {Paint({.035f, .034f, .032f}, .55f), Paint({.075f, .072f, .068f}, .4f)});
        Kept.Add(Lid);
        Covers = PalmTinyMany(Holder, Lid, false, false);
        TArray<FTransform> At;
        for (const FVector& Vent : Vents) At.Add(FTransform(Vent));
        if (Covers)
        {
            Covers->SetCullDistances(5000, 6000);
            Covers->AddInstances(At, false, true);
            Covers->RegisterComponent();
        }
        UMaterialInterface* const Dust = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/HotelNew/M_HN_Dust.M_HN_Dust"));
        UStaticMesh* const Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
        Cloud = Dust && Plane ? PalmTinyMany(Holder, Plane, false, false) : nullptr;
        if (Cloud)
        {
            Cloud->SetMaterial(0, Dust);
            Cloud->SetNumCustomDataFloats(4);
            CloudAt.Init(FTransform(FQuat::Identity, Vents[0], FVector(.001)), Puffs * Plumes);
            Cloud->AddInstances(CloudAt, false, true);
            Cloud->SetVisibility(false);
            Cloud->RegisterComponent();
        }
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_AIR start scraps=%d vents=%d steam=%d crumpled=%d"), Scraps.Num(), Vents.Num(), Cloud ? 1 : 0, bCrumpled ? 1 : 0);
    return true;
}

UPalmStreetAir::EBelow UPalmStreetAir::Below(const FVector& At, double Down, double& Z) const
{
    FHitResult Hit;
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmStreetAir), false);
    if (!GetWorld()->LineTraceSingleByObjectType(Hit, At + FVector(0., 0., 90.), At - FVector(0., 0., Down), FCollisionObjectQueryParams(ECC_WorldStatic), Query)) return EBelow::Nothing;
    if (Hit.bStartPenetrating || Hit.ImpactNormal.Z <= .9) return EBelow::Wall;
    Z = Hit.ImpactPoint.Z;
    return EBelow::Ground;
}

// A new place for one: along the kerb of a road near by. It does not appear before his eyes.
bool UPalmStreetAir::Home(FScrap& Scrap, const FVector& Eye, const FVector& Ahead, bool bShown)
{
    const double Turned = Dice.FRandRange(-180.f, 180.f);
    const FVector Way = Ahead.RotateAngleAxis(bShown ? Turned * .14 : Turned, FVector::UpVector);
    const double Off = bShown ? Dice.FRandRange(500.f, 1500.f) : Dice.FRandRange(900.f, 3300.f);
    if (!bShown && Off < 2200. && (Way | Ahead) > .55) return false;
    FVector Want = Eye + Way * Off;
    Want.Z = PalmBeachTraffic::RoadZ();
    FVector Best = FVector::ZeroVector, Along = FVector::ZeroVector;
    double Near = FMath::Square(1400.);
    for (int32 Id = 0; Id < PalmBeachTraffic::LaneCount(); ++Id)
    {
        const ph::traffic::GraphLane& Lane = PalmBeachTraffic::Lane(Id);
        FVector A = PH::ToUE(Lane.a), B = PH::ToUE(Lane.b);
        A.Z = B.Z = Want.Z;
        const FVector On = FMath::ClosestPointOnSegment(Want, A, B);
        if (const double D = FVector::DistSquared(On, Want); D < Near) { Near = D; Best = On; Along = (B - A).GetSafeNormal2D(); }
    }
    if (Along.IsZero()) return false;
    // Most lie in the gutter, some on the pavement.
    const FVector Right(-Along.Y, Along.X, 0.);
    FVector At = Best + Along * Dice.FRandRange(-250.f, 250.f) + Right * (Dice.FRand() < .6f ? Dice.FRandRange(440.f, 545.f) : Dice.FRandRange(580.f, 800.f));
    double Z = 0.;
    if (!Ground(At, Z)) return false;
    At.Z = Z + NearGround;
    Scrap.At = At;
    Scrap.Floor = Z;
    Scrap.V = FVector::ZeroVector;
    Scrap.Way = Along;
    Scrap.Slid = 0.;
    Scrap.Turn = FRotator(0., Dice.FRandRange(-180.f, 180.f), 0.);
    Scrap.Grown = bShown ? 1.f : 0.f;
    Scrap.bHome = true;
    Scrap.bAir = Scrap.bMoves = false;
    return true;
}

// Ten times a second: what whirls them up.
void UPalmStreetAir::Stir(double Now, const FVector& Eye)
{
    const auto Lift = [this](FScrap& Scrap, const FVector& V)
    {
        Scrap.V = V;
        Scrap.bAir = Scrap.bMoves = true;
        Scrap.Slid = 0.;
        Scrap.Spin = FRotator(Dice.FRandRange(-260.f, 260.f), Dice.FRandRange(-320.f, 320.f), Dice.FRandRange(-260.f, 260.f));
    };
    PalmCity::Since(GetWorld(), Heard, [&](const FPalmEvent& Event)
    {
        if (Event.Kind != EPalmEvent::Blast && Event.Kind != EPalmEvent::Collapse) return;
        for (FScrap& Scrap : Scraps)
        {
            const FVector Off = Scrap.At - Event.Where;
            const double D = Off.Size2D();
            if (Scrap.bHome && D < 1600.) Lift(Scrap, Off.GetSafeNormal2D() * (900. - D * .4) + FVector(0., 0., 560. - D * .2));
        }
    });
    const float Wet = PalmCity::Now(GetWorld()).Wet;
    // The helicopter of the police comes over: its wind meets the road, goes out over it on all sides and takes the paper along.
    FVector Under;
    if (float Hard = 0.f; FPalmPoliceHeli::Blows(*GetWorld(), Under, Hard))
        for (FScrap& Scrap : Scraps)
        {
            const FVector Off = Scrap.At - Under, Out = Off.GetSafeNormal2D();
            if (!Scrap.bHome || (Scrap.bAir && Scrap.At.Z > Scrap.Floor + 60.) || Off.SizeSquared2D() > FMath::Square(2400.) || Dice.FRand() > .35f * Hard * (1.f - .8f * Wet)) continue;
            Lift(Scrap, Out * Dice.FRandRange(260.f, 680.f) + FVector(-Out.Y, Out.X, 0.) * Dice.FRandRange(-240.f, 240.f) + FVector(0., 0., Dice.FRandRange(170.f, 420.f)));
        }
    int32 Left = 6;
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(GetWorld()))
    {
        const APalmVehicle* const Car = Each.Get();
        if (!Car || Car->IsHidden() || Car->GetSpeedKmh() < 16.f || FVector::DistSquared2D(Car->GetActorLocation(), Eye) > FMath::Square(3500.)) continue;
        const FVector Nose = Car->GetActorForwardVector().GetSafeNormal2D(), Side(-Nose.Y, Nose.X, 0.);
        const double Pace = Car->GetSpeedKmh() / .036;
        // The air closes behind the car, so that is where they go up.
        const FVector Tail = Car->GetActorLocation() - Nose * 230.;
        for (FScrap& Scrap : Scraps)
        {
            if (!Scrap.bHome || (Scrap.bAir && Scrap.At.Z > Scrap.Floor + 60.)) continue;
            const FVector Off = Scrap.At - Tail;
            const double Out = Off | Side;
            if (FMath::Abs(Off | Nose) > 260. || FMath::Abs(Out) > 330. || FMath::Abs(Off.Z) > 250. || Dice.FRand() < Wet * .8f) continue;
            Lift(Scrap, Nose * Pace * Dice.FRandRange(.22f, .45f) + Side * FMath::Sign(Out) * Dice.FRandRange(-60.f, 130.f) + FVector(0., 0., Dice.FRandRange(150.f, 330.f) * FMath::Clamp(Pace / 900., .6, 1.5)));
        }
        if (--Left <= 0) break;
    }
}

void UPalmStreetAir::Drift(FScrap& Scrap, float Dt, double Now, float Damp)
{
    // Gusts come up the street one behind the other, so not everything stirs at once.
    const double Phase = (Scrap.At | Scrap.Way) * .0016;
    double Gust = FMath::Sin(Now * .41) + .6 * FMath::Sin(Now * .93 + 1.) + .5 * FMath::Sin(Now * 1.7 - Phase * 2.) - .95;
    if (Now < GustUntil) Gust = .9;
    const double Wind = FMath::Max(0., Gust) * Scrap.Light * Damp;
    if (Scrap.bAir)
    {
        const FVector Blown = Scrap.Way * (60. + 260. * Wind);
        Scrap.V.X = FMath::FInterpTo(Scrap.V.X, Blown.X, Dt, 1.3);
        Scrap.V.Y = FMath::FInterpTo(Scrap.V.Y, Blown.Y, Dt, 1.3);
        Scrap.V.Z = FMath::Max(Scrap.V.Z - 330. * Dt, -95. + 45. * FMath::Sin(Now * 3.1 + Scrap.Size * 40.));
        Scrap.At += Scrap.V * Dt;
        // It rocks as it comes down.
        const FVector Rock = FVector(-Scrap.Way.Y, Scrap.Way.X, 0.) * (55. * FMath::Sin(Now * 2.6 + Scrap.Size * 60.));
        Scrap.At += Rock * Dt;
        Scrap.Turn += Scrap.Spin * Dt;
        Scrap.Spin *= FMath::Exp(-.55f * Dt);
        if (bCrumpled)
        {
            // A sheet rocks from side to side on its way, it does not roll like a wheel. So its upper side stays above, and that is the one the light is on.
            const auto Rocks = [](double& Lean, double& Rate)
            {
                Lean = FRotator::NormalizeAxis(Lean);
                if (FMath::Abs(Lean) <= 58.) return;
                Lean = FMath::Sign(Lean) * 58.;
                if (Lean * Rate > 0.) Rate *= -.82;
            };
            Rocks(Scrap.Turn.Pitch, Scrap.Spin.Pitch);
            Rocks(Scrap.Turn.Roll, Scrap.Spin.Roll);
        }
        if (Scrap.At.Z > Scrap.Floor + NearGround || Scrap.V.Z > 0.) return;
        Scrap.bAir = false;
        Scrap.At.Z = Scrap.Floor + NearGround;
        Scrap.V *= .4;
        Scrap.V.Z = 0.;
    }
    // Flat on the ground again.
    if (Scrap.Turn.Pitch != 0. || Scrap.Turn.Roll != 0.)
    {
        Scrap.Turn.Pitch = FMath::FInterpTo(FRotator::NormalizeAxis(Scrap.Turn.Pitch), 0., Dt, 9.);
        Scrap.Turn.Roll = FMath::FInterpTo(FRotator::NormalizeAxis(Scrap.Turn.Roll), 0., Dt, 9.);
        if (FMath::Abs(Scrap.Turn.Pitch) + FMath::Abs(Scrap.Turn.Roll) < .5) Scrap.Turn.Pitch = Scrap.Turn.Roll = 0.;
    }
    const double Push = Wind > .12 && Scrap.Slid < 1200. ? Wind * 330. : 0.;
    const FVector Want = Scrap.Way * Push;
    Scrap.V = FMath::VInterpTo(Scrap.V, Want, Dt, Push > 0. ? 2.2 : 3.5);
    Scrap.V.Z = 0.;
    const double Pace = Scrap.V.Size2D();
    Scrap.bMoves = Pace > 4. || Scrap.Turn.Pitch != 0. || Scrap.Turn.Roll != 0.;
    if (Pace <= 4.) return;
    Scrap.At += Scrap.V * Dt;
    Scrap.Slid += Pace * Dt;
    Scrap.At.Z = Scrap.Floor + NearGround + FMath::Abs(FMath::Sin(Now * 9. + Scrap.Size * 30.)) * FMath::Min(5., Pace * .03);
    Scrap.Turn.Yaw += Pace * .45 * FMath::Sin(Now * 1.3 + Scrap.Size * 50.) * Dt;
    // Now and then the wind gets under it.
    if (Pace > 120. && Dice.FRand() < .5f * Dt)
    {
        Scrap.bAir = true;
        Scrap.V.Z = Dice.FRandRange(110.f, 210.f);
        Scrap.Spin = FRotator(Dice.FRandRange(-220.f, 220.f), Dice.FRandRange(-160.f, 160.f), Dice.FRandRange(-220.f, 220.f));
    }
}

void UPalmStreetAir::Steam(float Dt, double Now, const FVector& Eye)
{
    if (!Cloud) return;
    const bool bWant = CVarSteam.GetValueOnGameThread() != 0;
    if (Now >= ChooseAt)
    {
        ChooseAt = Now + .5;
        TArray<int32, TInlineAllocator<Plumes>> Best;
        if (bWant)
            for (int32 Turn = 0; Turn < Plumes; ++Turn)
            {
                int32 First = INDEX_NONE;
                double Near = FMath::Square(6500.);
                for (int32 I = 0; I < Vents.Num(); ++I)
                    if (const double D = FVector::DistSquared(Vents[I], Eye); D < Near && !Best.Contains(I)) { Near = D; First = I; }
                if (First == INDEX_NONE) break;
                Best.Add(First);
            }
        for (FPlume& Each : Plume)
        {
            if (Each.Vent != INDEX_NONE && !Best.Contains(Each.Vent)) { if (Each.Level <= 0.f) Each.Vent = INDEX_NONE; }
            else if (Each.Vent != INDEX_NONE) Best.Remove(Each.Vent);
        }
        for (FPlume& Each : Plume) if (Each.Vent == INDEX_NONE && Best.Num()) { Each.Vent = Best[0]; Each.Level = .001f; Best.RemoveAt(0); }
    }
    const float Strength = FMath::Lerp(.16f, bCrumpled ? .21f : .34f, PalmCity::Dark(GetWorld())) * (UPalmMapStage::DayRaised(GetWorld()) ? .6f : 1.f);
    bool bAny = false;
    for (int32 P = 0; P < Plumes; ++P)
    {
        FPlume& Each = Plume[P];
        const bool bNear = bWant && Each.Vent != INDEX_NONE && FVector::DistSquared(Vents[Each.Vent], Eye) < FMath::Square(6800.);
        if (Each.Vent != INDEX_NONE) Each.Level = FMath::Clamp(Each.Level + (bNear ? 1.f : -1.f) * Dt / 1.5f, 0.f, 1.f);
        const bool bShow = Each.Vent != INDEX_NONE && Each.Level > 0.f;
        bAny |= bShow;
        for (int32 I = 0; I < Puffs; ++I)
        {
            FTransform& At = CloudAt[P * Puffs + I];
            if (!bShow) { At.SetScale3D(FVector(.001)); continue; }
            // Each puff is a matter of the clock: out of the cover, up, wider, away with the wind.
            const double Clock = Now / PuffLife + double(I) / Puffs + P * .37, Age = FMath::Frac(Clock);
            const float Seed = float(FMath::Frac((FMath::FloorToDouble(Clock) * 7. + I) * .381966));
            const double Lean = Age * Age;
            const FVector Where = Vents[Each.Vent] + FVector((-90. + 70. * FMath::Sin(Now * .31)) * Lean + (Seed - .5) * 40., (120. * FMath::Sin(Now * .23 + 1.)) * Lean + (Seed - .5) * 30., 25. + 330. * FMath::Pow(Age, .8));
            const double Wide = FMath::Lerp(55., 260., FMath::Pow(Age, .75));
            const FVector ToEye = (Eye - Where).GetSafeNormal();
            At = FTransform(FRotationMatrix::MakeFromZX(ToEye, FVector::UpVector.RotateAngleAxis(Seed * 360. + Age * 25., ToEye)).ToQuat(), Where, FVector(Wide / 100., Wide / 100., 1.));
            // Not a wall of white when the camera stands in it.
            const float Clear = float(FMath::Clamp((FVector::Dist(Eye, Where) - 250.) / 300., 0., 1.));
            const float Thick = Strength * Each.Level * Clear * float(FMath::Min(1., Age * 6.) * (1. - Age));
            const float Data[4] = {Thick * 2.2f, float(Age) * .55f, Seed, 0.f};
            Cloud->SetCustomData(P * Puffs + I, MakeArrayView(Data, 4), false);
        }
        if (Each.Level <= 0.f && !bNear) Each.Vent = INDEX_NONE;
    }
    if (bAny != bSteams) { bSteams = bAny; Cloud->SetVisibility(bAny); }
    if (bAny) Cloud->BatchUpdateInstancesTransforms(0, CloudAt, true, false, false);         // the places and the numbers of each puff go to the renderer by themselves
}

void UPalmStreetAir::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UWorld* const World = GetWorld();
    if (!CVarAir.GetValueOnGameThread())
    {
        if (Holder || bFailed) Clear();
        return;
    }
    if (bFailed || !PalmMap::Of(World).bLanes || !Black.Look(World)) return;
    const double Now = World->GetTimeSeconds();
    if (!bReady)
    {
        if (!Black.bGround) return;         // the covers lie on it
        if (!Black.bNow && Began < 0.) Began = Now;
        if (!Black.bNow && Now < Began + 7.) return;
        bReady = Black.Build([this]() { return Build() || bFailed; }) && !bFailed;
        return;
    }
    if (Black.bNow || World->IsPaused()) return;
    if (!IsValid(Holder) || bCrumpled != (CVarPaper.GetValueOnGameThread() != 0)) { Clear(); return; }
    FVector Eye, Ahead;
    if (!EyeOf(World, Eye, Ahead)) return;
    const float Dt = FMath::Min(DeltaSeconds, .05f);
    if (Dt <= 0.f) return;
    if (Now >= StirAt) { StirAt = Now + .1; Stir(Now, Eye); }

    // One a frame is looked after: brought home when it is lost.
    HomeNext = (HomeNext + 1) % Scraps.Num();
    if (FScrap& Scrap = Scraps[HomeNext]; !Scrap.bHome || FVector::DistSquared(Scrap.At, Eye) > FMath::Square(Far + 400.)) { Scrap.bHome = false; Home(Scrap, Eye, Ahead, false); }
    // And of those that move, one asks what is below it now: the kerb is a step.
    for (int32 I = 0; I < Scraps.Num(); ++I)
    {
        FloorNext = (FloorNext + 1) % Scraps.Num();
        FScrap& Scrap = Scraps[FloorNext];
        if (!Scrap.bHome || !Scrap.bMoves) continue;
        double Z = 0.;
        // One that a blast threw up is metres above the street, which is still there.
        const EBelow Is = Below(Scrap.At, Scrap.bAir ? FMath::Max(260., Scrap.At.Z - Scrap.Floor + 150.) : 260., Z);
        if (Is == EBelow::Ground) Scrap.Floor = Z;
        else if (Is == EBelow::Wall || !Scrap.bAir) { Scrap.V = FVector(-Scrap.V.X * .3, -Scrap.V.Y * .3, Scrap.V.Z); Scrap.Slid = 1.e6; }         // a wall, or nothing at all
        break;
    }

    const float Damp = FMath::Max(0.f, 1.f - 1.6f * PalmCity::Now(World).Wet);         // wet paper sticks to the road
    int32 First = 0;
    for (int32 K = 0; K < Kinds; ++K)
    {
        bool bAny = false;
        for (int32 I = 0; I < CountOf[K]; ++I)
        {
            FScrap& Scrap = Scraps[First + I];
            FTransform& At = Swarms[K].At[I];
            if (!Scrap.bHome)
            {
                if (At.GetScale3D().X > .01) { Swarms[K].Park(I); bAny = true; }
                continue;
            }
            const FVector Was = Scrap.At;
            Drift(Scrap, Dt, Now, Damp);
            const bool bGrows = Scrap.Grown < 1.f;
            if (bGrows) Scrap.Grown = FMath::Min(1.f, Scrap.Grown + Dt * 3.f);
            if (!bGrows && !Scrap.bMoves && !Scrap.bAir && Was == Scrap.At && At.GetLocation() == Scrap.At) continue;
            // One that flies past the very lens is a grey wall for a moment, and a car throws them up right before the camera that follows it.
            const float Clear = bCrumpled && Scrap.bAir ? FMath::Clamp(float(FVector::Dist(Scrap.At, Eye) - 200.) / 330.f, 0.f, 1.f) : 1.f;
            At = FTransform(Scrap.Turn.Quaternion(), Scrap.At, FVector(FMath::Max(.001f, Scrap.Size * Scrap.Grown * Clear)));
            bAny = true;
        }
        if (bAny) Swarms[K].Flush();
        First += CountOf[K];
    }
    Steam(Dt, Now, Eye);
}

void UPalmStreetAir::Try()
{
    FVector Eye, Ahead;
    if (!bReady || !EyeOf(GetWorld(), Eye, Ahead)) { UE_LOG(LogTemp, Display, TEXT("PALM_AIR try: not ready")); return; }
    int32 Down = 0;
    for (FScrap& Scrap : Scraps) for (int32 Turn = 0; Turn < 4; ++Turn) if (Home(Scrap, Eye, Ahead, true)) { ++Down; break; }
    GustUntil = GetWorld()->GetTimeSeconds() + 9.;
    UE_LOG(LogTemp, Display, TEXT("PALM_AIR try scraps=%d"), Down);
}

static FAutoConsoleCommandWithWorld GPalmAirTryCommand(TEXT("palm.StreetAir.Try"),
    TEXT("Strews the paper before the camera and lets a gust go."),
    FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World) { if (UPalmStreetAir* const Air = World ? World->GetSubsystem<UPalmStreetAir>() : nullptr) Air->Try(); }));
