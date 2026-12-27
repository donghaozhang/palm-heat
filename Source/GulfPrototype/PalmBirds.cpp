#include "PalmBirds.h"

#include "PalmCityState.h"
#include "PalmArmory.h"
#include "PalmMap.h"
#include "PalmMapBeachTraffic.h"
#include "PalmRoster.h"
#include "PalmSound.h"
#include "PalmThin.h"
#include "PalmVehicle.h"
#include "PHConv.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
TAutoConsoleVariable<int32> CVarBirds(TEXT("palm.Birds"), 1, TEXT("1 = gulls circle on the beach side and pigeons sit on the pavement, and fly up from whoever runs at them and from a bang. 0 = no birds. -PalmBirds=0 does the same from the start."));
TAutoConsoleVariable<int32> CVarRoost(TEXT("palm.Birds.Roost"), 1, TEXT("1 = the two flocks of gulls that circle leave for the sea in the rain, and one of them at night. 0 = they circle at any hour."));

TAutoConsoleVariable<int32> CVarPlumage(TEXT("palm.Birds.Plumage"), 1, TEXT("1 = light comes through their wings and their bellies are pale, the gulls have fuller wings, and those far away are drawn a little larger, or they fall apart into dots. 0 = as before."));

constexpr int32 Gulls = 14, Pigeons = 9, FlocksOfEach = 3;
constexpr double PigeonsSeen = 5500.;           // farther from the camera they are not drawn

// The water's side of the city: +1 or -1 along X, 0 without a table.
double Shore()
{
    double At = 0.;
#define PALM_DRESS_SHORE(X, Z) At = X;
#include "PalmMapBeach_Dress.inl"
    return FMath::Sign(At);
}

FVector Flat(const FVector& V) { return FVector(V.X, V.Y, 0.).GetSafeNormal(); }

// Along +X, 55 cm long; the wings begin at (3, 4, 2) and are 56 cm each. The pigeon: 32 cm, (2, 3, 2), 29 cm.
FPalmTiny GullBody()
{
    FPalmTiny Shape;
    const FPalmTiny::FRing Rings[] = {{-20.f, .5f, 1.6f, 1.2f}, {-11.f, 0.f, 4.6f, 4.2f}, {0.f, 0.f, 6.2f, 5.8f}, {10.f, 1.2f, 5.2f, 5.2f}, {16.f, 3.2f, 3.7f, 3.9f}, {21.f, 4.2f, 3.4f, 3.6f}, {25.f, 3.8f, 1.5f, 1.7f}};
    Shape.Loft(Rings, 7, 0);
    const FPalmTiny::FRing Beak[] = {{25.f, 3.6f, 1.2f, 1.2f}, {31.f, 2.6f, .3f, .4f}};
    Shape.Loft(Beak, 4, 3);
    Shape.Quad(FVector(-17., -2.5, .8), FVector(-17., 2.5, .8), FVector(-31., 7.5, .8), FVector(-31., -7.5, .8), 0);
    return Shape;
}
FPalmTiny GullWing(double Side)
{
    FPalmTiny Shape;
    const auto P = [Side](double X, double Y, double Z) { return FVector(X, Y * Side, Z); };
    Shape.Quad(P(7., 0., 0.), P(9., 25., 3.5), P(-5., 25., 2.5), P(-8., 0., 0.), 1);
    Shape.Quad(P(9., 25., 3.5), P(1., 46., 2.), P(-7., 46., 1.5), P(-5., 25., 2.5), 1);
    Shape.Tri(P(1., 46., 2.), P(-10., 58., .5), P(-7., 46., 1.5), 2);
    return Shape;
}
// The same span, but as deep as a gull's wing is, with the grey of its back, a white edge behind and a black tip.
FPalmTiny GullWingFull(double Side)
{
    FPalmTiny Shape;
    const auto P = [Side](double X, double Y, double Z) { return FVector(X, Y * Side, Z); };
    Shape.Quad(P(9., 0., 0.), P(12., 25., 3.5), P(-3., 25., 2.8), P(-7., 0., 0.), 1);
    Shape.Quad(P(-7., 0., 0.), P(-3., 25., 2.8), P(-9., 25., 2.2), P(-13., 0., 0.), 0);
    Shape.Quad(P(12., 25., 3.5), P(4., 45., 2.2), P(-4., 45., 1.8), P(-3., 25., 2.8), 1);
    Shape.Quad(P(-3., 25., 2.8), P(-4., 45., 1.8), P(-9., 43., 1.4), P(-9., 25., 2.2), 0);
    Shape.Quad(P(4., 45., 2.2), P(-9., 60., .6), P(-12., 58., .4), P(-9., 43., 1.4), 2);
    return Shape;
}
FPalmTiny PigeonBody()
{
    FPalmTiny Shape;
    const FPalmTiny::FRing Rings[] = {{-11.f, 0.f, 1.6f, 1.4f}, {-5.f, 0.f, 4.f, 4.f}, {2.f, .6f, 5.f, 5.f}, {7.f, 2.6f, 3.9f, 4.4f}};
    Shape.Loft(Rings, 7, 0);
    const FPalmTiny::FRing Neck[] = {{6.f, 3.f, 3.6f, 4.f}, {10.f, 7.f, 2.1f, 2.6f}, {13.f, 8.4f, 1.9f, 2.f}, {14.5f, 8.2f, .8f, .9f}};
    Shape.Loft(Neck, 6, 3);
    Shape.Quad(FVector(-9., -2.5, .4), FVector(-9., 2.5, .4), FVector(-19., 4.2, -.4), FVector(-19., -4.2, -.4), 2);
    return Shape;
}
FPalmTiny PigeonWing(double Side)
{
    FPalmTiny Shape;
    const auto P = [Side](double X, double Y, double Z) { return FVector(X, Y * Side, Z); };
    Shape.Quad(P(5., 0., 0.), P(6., 13., 1.5), P(-2., 13., 1.), P(-4., 0., 0.), 1);
    Shape.Quad(P(-4., 0., 0.), P(-2., 13., 1.), P(-5., 13., .8), P(-7., 0., 0.), 2);
    Shape.Quad(P(6., 13., 1.5), P(-2., 28., .4), P(-7., 26., .3), P(-5., 13., .8), 1);
    return Shape;
}
}

void UPalmBirds::Deinitialize()
{
    Holder = nullptr;        // it goes with the world
    Clear();
    Super::Deinitialize();
}

void UPalmBirds::Clear()
{
    if (IsValid(Holder)) Holder->Destroy();
    Holder = nullptr;
    Shapes.Reset();
    Paints.Reset();
    Flocks.Reset();
    for (FPalmSwarm& Each : Swarms) Each = FPalmSwarm();
    bReady = bFailed = false;
    Began = -1.;
    BuildSeconds = 0.;
}

bool UPalmBirds::Build()
{
    const double From = FPlatformTime::Seconds();
    if (!Holder)
    {
        Holder = PalmTinyHolder(*GetWorld());
        bPlumage = CVarPlumage.GetValueOnGameThread() != 0;
        const FLinearColor Tints[8] = {
            {.72f, .72f, .70f}, {.33f, .36f, .40f}, {.025f, .025f, .03f}, {.75f, .30f, .03f},
            {.17f, .19f, .23f}, {.30f, .32f, .36f}, {.045f, .05f, .06f}, {.06f, .13f, .12f}};
        for (int32 I = 0; I < 8; ++I) Paints.Add(PalmTinyPaint(this, Tints[I], I == 7 ? .35f : .75f));
        bFailed = !Holder || Paints.Contains(nullptr);
        if (bFailed) UE_LOG(LogTemp, Warning, TEXT("PALM_BIRDS none: the paint is not there"));
        return false;
    }
    if (const int32 Which = Shapes.Num(); Which < 6)
    {
        const bool bGull = Which < 3;
        const FPalmTiny Shape = Which == 0 ? GullBody() : Which == 1 ? (bPlumage ? GullWingFull(-1.) : GullWing(-1.)) : Which == 2 ? (bPlumage ? GullWingFull(1.) : GullWing(1.)) : Which == 3 ? PigeonBody() : Which == 4 ? PigeonWing(-1.) : PigeonWing(1.);
        UMaterialInterface* Slots[4];
        for (int32 I = 0; I < 4; ++I) Slots[I] = Paints[(bGull ? 0 : 4) + I];
        // Nothing throws light up at them: with a body's own normals whatever flies over him is a black cut-out.
        Shapes.Add(bPlumage ? PalmThin(this, Shape, Slots, Which % 3 ? 1.f : .64f) : Shape.Make(this, Slots));
        FEye View;
        Eye(View);
        // A pigeon on the ground needs its shadow, a gull up there does not.
        bFailed = !Swarms[Which].Start(Holder, Shapes.Last(), FlocksOfEach * (bGull ? Gulls : Pigeons), Which == 3, View.At);
        if (bFailed) UE_LOG(LogTemp, Warning, TEXT("PALM_BIRDS none: shape %d could not be built"), Which);
        PalmCity::Did(TEXT("bird shape"));
        BuildSeconds += FPlatformTime::Seconds() - From;
        return false;
    }
    for (int32 F = 0; F < FlocksOfEach * 2; ++F)
    {
        FFlock& Flock = Flocks.AddDefaulted_GetRef();
        Flock.bGull = F < FlocksOfEach;
        Flock.bLands = !Flock.bGull || F == FlocksOfEach - 1;
        Flock.Turn = F % 2 ? -1.f : 1.f;
        Flock.LookAt = GetWorld()->GetTimeSeconds() + .3 * F;
        Flock.Birds.SetNum(Flock.bGull ? Gulls : Pigeons);
        for (FBird& Bird : Flock.Birds) Bird.Size = Dice.FRandRange(.9f, 1.12f);
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_BIRDS start gulls=%d pigeons=%d ms=%.1f plumage=%d"), Gulls * FlocksOfEach, Pigeons * FlocksOfEach, BuildSeconds * 1000., bPlumage ? 1 : 0);
    return true;
}

bool UPalmBirds::Eye(FEye& Out) const
{
    const APlayerController* const PC = GetWorld()->GetFirstPlayerController();
    if (!PC || !PC->PlayerCameraManager) return false;
    Out.At = PC->PlayerCameraManager->GetCameraLocation();
    Out.Ahead = PC->PlayerCameraManager->GetCameraRotation().Vector();
    Out.Cone = FMath::DegreesToRadians(FMath::Clamp(PC->PlayerCameraManager->GetFOVAngle(), 5.f, 120.f) * .5f) + .2f;
    return true;
}

bool UPalmBirds::Seen(const FEye& Eye, const FVector& At, double Size)
{
    const FVector To = At - Eye.At;
    const double Far = FMath::Max(To.Size(), 1.);
    return FMath::Acos(FMath::Clamp((To | Eye.Ahead) / Far, -1., 1.)) < Eye.Cone + FMath::Atan(Size / Far);
}

// The flat ground there, if something could stand on it.
bool UPalmBirds::Floor(const FVector& At, double Up, double Down, FVector& Out) const
{
    FHitResult Hit;
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmBirds), false);
    if (!GetWorld()->LineTraceSingleByObjectType(Hit, At + FVector(0., 0., Up), At - FVector(0., 0., Down), FCollisionObjectQueryParams(ECC_WorldStatic), Query)) return false;
    if (Hit.bStartPenetrating || Hit.ImpactNormal.Z < .95) return false;
    Out = Hit.ImpactPoint;
    return !GetWorld()->OverlapAnyTestByObjectType(Out + FVector(0., 0., 75.), FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(60.f), Query);
}

// One try at a new place. It is out of sight, or far enough that they can come into sight there.
bool UPalmBirds::Find(const FFlock& Flock, const FEye& Eye, FVector& Middle, FVector& Above) const
{
    const double Ground = PalmBeachTraffic::RoadZ() + 15.;
    FVector Ahead = Flat(Eye.Ahead);
    if (Ahead.IsZero()) Ahead = FVector::ForwardVector;
    static const double Side = Shore();
    const FVector Sea = Side != 0. ? FVector(Side, 0., 0.) : FVector(-Ahead.Y, Ahead.X, 0.);
    FVector At = Eye.At;
    At.Z = Ground;
    if (Flock.bGull)
    {
        if (!Flock.bLands)
        {
            Middle = Above = At + Ahead * FMath::FRandRange(4000., 9000.) + Sea * FMath::FRandRange(2500., 7000.);
            return true;
        }
        At += Ahead * FMath::FRandRange(3000., 6500.) + Sea * FMath::FRandRange(1500., 5000.);
        if (PalmBeachTraffic::OnCarriageway(At.X, At.Y) || !Floor(At, 250., 250., Middle)) return false;
        Above = Middle;
        return !Seen(Eye, Middle, 300.) || FVector::DistSquared(Middle, Eye.At) > FMath::Square(3000.);
    }
    // The pavement beside one of the lanes near here.
    const FVector Near = At + Ahead * FMath::FRandRange(-1000., 3500.);
    int32 Good = 0;
    FVector Kerb = FVector::ZeroVector, Right = FVector::ZeroVector;
    for (int32 Id = 0; Id < PalmBeachTraffic::LaneCount(); ++Id)
    {
        const ph::traffic::GraphLane& Lane = PalmBeachTraffic::Lane(Id);
        FVector A = PH::ToUE(Lane.a), B = PH::ToUE(Lane.b);
        A.Z = B.Z = Ground;
        const FVector On = FMath::ClosestPointOnSegment(Near, A, B), Way = (B - A).GetSafeNormal();
        if (FVector::DistSquared(On, Near) > FMath::Square(3000.) || FMath::FRandRange(0.f, float(++Good)) > 1.f) continue;
        Kerb = On + Way * FMath::FRandRange(-600., 600.);
        Right = FVector(-Way.Y, Way.X, 0.);
    }
    if (Good == 0) return false;
    const FVector Place = Kerb + Right * FMath::FRandRange(760., 1150.);
    const double Far = FVector::Dist2D(Place, Eye.At);
    if (Far < 1500. || Far > 4500. || (Far < 3000. && Seen(Eye, Place, 300.)) || PalmBeachTraffic::OnCarriageway(Place.X, Place.Y)) return false;
    if (!Floor(Place, 200., 200., Middle) || FMath::Abs(Middle.Z - Ground) > 60.) return false;
    Above = Kerb - Right * 240.;        // over the middle of the street there are no houses
    Above.Z = Middle.Z;
    return true;
}

// The flock is there now, and nobody saw it come.
void UPalmBirds::Settle(FFlock& Flock, const FVector& Middle, const FVector& Above, bool bAtOnce)
{
    const double Now = GetWorld()->GetTimeSeconds();
    Flock.Middle = Middle;
    Flock.Above = Above;
    Flock.bHome = true;
    Flock.HomeAt = Now;
    Flock.CalmAt = Now;
    const bool bSits = Flock.bLands;
    for (FBird& Bird : Flock.Birds)
    {
        const float Angle = Dice.FRandRange(0.f, 2.f * UE_PI);
        const FVector Out(FMath::Cos(Angle), FMath::Sin(Angle), 0.);
        Bird.Is = bSits ? EBird::Ground : EBird::Round;
        Bird.Radius = Flock.bGull ? Dice.FRandRange(1100.f, 2400.f) : Dice.FRandRange(600.f, 1050.f);
        Bird.Height = Flock.bGull ? Dice.FRandRange(1200.f, 2500.f) : Dice.FRandRange(950.f, 1400.f);
        Bird.Spot = Middle + Out * (Flock.bGull ? Dice.FRandRange(60.f, 420.f) : Dice.FRandRange(25.f, 210.f));
        Bird.At = bSits ? Bird.Spot : Above + Out * Bird.Radius + FVector(0., 0., Bird.Height);
        Bird.V = bSits ? FVector::ZeroVector : FVector(-Out.Y, Out.X, 0.) * (850. * Flock.Turn);
        Bird.Yaw = bSits ? Dice.FRandRange(-180.f, 180.f) : float(Bird.V.Rotation().Yaw);
        Bird.Bank = Bird.Pitch = Bird.Pace = 0.f;
        Bird.Fold = bSits ? 1.f : 0.f;
        Bird.Beat = Dice.FRandRange(0.f, 6.f);
        Bird.Glide = Dice.FRand();
        Bird.Nod = -1.f;
        Bird.UpAt = -1.;
        Bird.Next = Now + Dice.FRandRange(0.f, 1.5f);
        Bird.Grown = bAtOnce ? 1.f : 0.f;
    }
}

int32 UPalmBirds::Scare(FFlock& Flock, const FVector& Where, double Radius, const TCHAR* By, double Now)
{
    if (!Flock.bHome) return 0;
    int32 Off = 0;
    for (FBird& Bird : Flock.Birds)
    {
        if (FVector::DistSquared2D(Bird.At, Where) > FMath::Square(Radius)) continue;
        if (Bird.Is == EBird::Round) { Bird.V += Flat(Bird.At - Where) * 260. + FVector(0., 0., 120.); continue; }
        if (Bird.Is != EBird::Ground || Bird.UpAt >= 0.) continue;
        Bird.UpAt = Now + Dice.FRandRange(0.f, .35f);
        // Away from it, and not into the house behind the pavement.
        const FVector Away = (Flat(Bird.At - Where) + Flat(Flock.Above - Bird.At) * (Flock.bGull ? 0. : 1.1)).GetSafeNormal();
        Bird.Flees = (Away.IsZero() ? FVector::ForwardVector : Away).RotateAngleAxis(Dice.FRandRange(-45.f, 45.f), FVector::UpVector);
        ++Off;
    }
    if (Off == 0) return 0;
    // When some go, all go, and those that were about to come down stay up: the flock finds its next place together.
    for (FBird& Bird : Flock.Birds)
    {
        if (Bird.Is == EBird::Round) { Bird.UpAt = -1.; continue; }
        if (Bird.Is == EBird::Up || Bird.UpAt >= 0.) continue;
        Bird.Flees = (Flat(Bird.At - Where) + Flat(Flock.Above - Bird.At)).GetSafeNormal2D().RotateAngleAxis(Dice.FRandRange(-40.f, 40.f), FVector::UpVector);
        if (Bird.Is == EBird::Ground) Bird.UpAt = Now + Dice.FRandRange(.15f, .6f);
        else { Bird.Is = EBird::Up; Bird.Next = Now + Dice.FRandRange(.8f, 1.3f); }
        ++Off;
    }
    Flock.CalmAt = Now + Dice.FRandRange(8.f, 15.f);
    Flock.LookAt = Flock.CalmAt;
    if (Flock.bShown)
    {
        for (int32 I = 0; I < 3; ++I) UPalmSound::Play(GetWorld(), TEXT("cloth_rustle"), Flock.Middle + FVector(I * 60., 0., 60. * I), .8f, 1.5f + .15f * I, UPalmSound::Voice);
        if (Now > SaidAt + 1.)
        {
            SaidAt = Now;
            UE_LOG(LogTemp, Display, TEXT("PALM_BIRDS scared kind=%s birds=%d by=%s"), Flock.bGull ? TEXT("gull") : TEXT("pigeon"), Off, By);
        }
    }
    return Off;
}

// Ten times a second: who frightens them.
void UPalmBirds::Watch(double Now)
{
    UWorld* const World = GetWorld();
    PalmCity::Since(World, Heard, [&](const FPalmEvent& Event)
    {
        const double Radius = Event.Kind == EPalmEvent::Shot || Event.Kind == EPalmEvent::Blast || Event.Kind == EPalmEvent::Collapse ? 4500. : Event.Kind == EPalmEvent::Crash ? 2500. : 0.;
        if (Radius > 0.) for (FFlock& Flock : Flocks) Scare(Flock, Event.Where, Radius, TEXT("bang"), Now);
    });

    const APlayerController* const PC = World->GetFirstPlayerController();
    const APawn* const Hero = PC ? PC->GetPawn() : nullptr;
    const bool bDrives = Hero && Cast<APalmVehicle>(Hero);
    for (FFlock& Flock : Flocks)
    {
        if (!Flock.bHome || !Flock.bLands || !Flock.bShown || !Flock.Birds.ContainsByPredicate([](const FBird& B) { return B.Is == EBird::Ground && B.UpAt < 0.; })) continue;
        const FVector& Middle = Flock.Middle;
        if (Hero && !bDrives && FVector::DistSquared(Hero->GetActorLocation(), Middle) < FMath::Square(1600.))
        {
            const double Pace = Hero->GetVelocity().Size2D();
            const double Radius = Pace > 330. ? 620. : Pace > 60. ? 260. : 110.;
            if (Scare(Flock, Hero->GetActorLocation(), Radius, TEXT("hero"), Now)) continue;
        }
        for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(World))
        {
            const APalmVehicle* const Car = Each.Get();
            if (!Car || FVector::DistSquared2D(Car->GetActorLocation(), Middle) > FMath::Square(1400.) || Car->GetSpeedKmh() < 11.f) continue;
            // The traffic goes by six metres away and they are used to it.
            if (Scare(Flock, Car->GetActorLocation() + Car->GetActorForwardVector() * 150., Car == Hero ? 620. : 430., TEXT("car"), Now)) break;
        }
        for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(World))
        {
            const ACharacter* const Who = Each.Get();
            if (!Who || Who == Hero || Who->IsHidden() || FVector::DistSquared2D(Who->GetActorLocation(), Middle) > FMath::Square(500.)) continue;
            for (FBird& Bird : Flock.Birds)
            {
                const FVector Off = Bird.At - Who->GetActorLocation();
                if (Bird.Is != EBird::Ground || Off.SizeSquared2D() > FMath::Square(130.)) continue;
                Bird.V = Flat(Off) * 95.;       // out of the way, on foot
                Bird.Pace = .5f;
                Bird.Nod = -1.f;
            }
        }
    }
}

// Whether a flock is still where the picture is, and if not, where it goes.
void UPalmBirds::Keep(FFlock& Flock, const FEye& Eye, double Now)
{
    if (Now < Flock.LookAt) return;
    Flock.LookAt = Now + Dice.FRandRange(.4f, .7f);
    // Landing tests start below the roofline. Allow space for the whole
    // flock, including the spread of its outermost birds and a short run-up.
    const auto* Shop = Flock.bLands ? FPalmArmory::Find(GetWorld()) : nullptr;
    const auto Sheltered = [&](const FVector& Point)
    {
        return Shop && Shop->BeneathRoof(Point, Flock.bGull ? 795. : 517.);
    };
    if (Flock.bHome && Sheltered(Flock.Middle)) Flock.bHome = false;
    const FVector& At = Flock.bHome ? Flock.Middle : Eye.At;
    const double Far = FVector::Dist2D(At, Eye.At);
    const bool bBehind = ((At - Eye.At) | Flat(Eye.Ahead)) < 0.;
    const bool bLost = !Flock.bHome || (Now > FMath::Max(Flock.KeepUntil, Flock.HomeAt + 6.) && (Flock.bGull ? Far > 16000. || (bBehind && Far > 6000.) : Far > 6000. || (bBehind && Far > 3500.)));
    const bool bInAir = Flock.bLands && Flock.bHome && Flock.Birds.ContainsByPredicate([](const FBird& B) { return B.Is == EBird::Round; });
    // In the rain, and one flock of the two at night, those in the air go out over the water: their circle drifts away, and they follow it.
    if (Flock.bGull && !Flock.bLands && Now > Flock.KeepUntil && CVarRoost.GetValueOnGameThread() != 0)
    {
        const FPalmCityState& City = PalmCity::Now(GetWorld());
        if (City.Rain > .3f || (Flock.Turn > 0.f && PalmCity::Dark(GetWorld()) > .85f))
        {
            static const double Out = Shore();
            if (Flock.bHome && Far > 20000.) Flock.bHome = false;
            if (Flock.bHome) { Flock.Middle.X += (Out != 0. ? Out : 1.) * 420.; Flock.Above.X = Flock.Middle.X; }
            return;
        }
    }
    if (!bLost && !(bInAir && Now >= Flock.CalmAt)) return;
    // Pigeons sleep at night.
    if (!Flock.bGull && PalmCity::IsNight(GetWorld()))
    {
        if (bLost) Flock.bHome = false;
        return;
    }
    if (bLost && Flock.bHome)
        for (const FBird& Bird : Flock.Birds) if (FVector::DistSquared(Bird.At, Eye.At) < FMath::Square(Flock.bGull ? 11000. : PigeonsSeen) && Seen(Eye, Bird.At, 100.)) return;
    FVector Middle, Above;
    if (!Find(Flock, Eye, Middle, Above) || Sheltered(Middle)) return;
    if (bLost) { Settle(Flock, Middle, Above, false); return; }
    // They come down again, one after the other.
    Flock.Middle = Middle;
    Flock.Above = Above;
    Flock.HomeAt = Now;
    Flock.CalmAt = Now + 5.;
    for (FBird& Bird : Flock.Birds)
    {
        if (Bird.Is == EBird::Ground) continue;         // it would walk there
        const float Angle = Dice.FRandRange(0.f, 2.f * UE_PI);
        Bird.Spot = Middle + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.) * (Flock.bGull ? Dice.FRandRange(60.f, 420.f) : Dice.FRandRange(25.f, 210.f));
        if (Bird.Is == EBird::Round) Bird.UpAt = Now + Dice.FRandRange(0.f, 2.5f);       // then it goes down
    }
}

void UPalmBirds::Step(const FFlock& Flock, FBird& Bird, float Dt, double Now)
{
    const float Was = Bird.Yaw;
    Bird.Grown = FMath::Min(1.f, Bird.Grown + Dt * 1.2f);
    float Rate = Flock.bGull ? 3.f : 6.f, Tilt = 0.f, Folds = 0.f;
    bool bGlides = false;
    FVector Wanted = Bird.V;
    double Grip = 2.;
    switch (Bird.Is)
    {
    case EBird::Ground:
    {
        if (Bird.UpAt >= 0. && Now >= Bird.UpAt)
        {
            Bird.Is = EBird::Up;
            Bird.UpAt = -1.;
            Bird.Next = Now + Dice.FRandRange(.8f, 1.3f);
            Bird.V = Bird.Flees * 180. + FVector(0., 0., 260.);
            Bird.Beat = 0.f;
            Bird.Glide = 0.f;
            return;
        }
        Folds = 1.f;
        bGlides = true;
        if (Bird.Nod >= 0.f)
        {
            Bird.Nod += Dt / .36f;
            Tilt = -34.f * FMath::Sin(FMath::Min(Bird.Nod, 1.f) * UE_PI);
            if (Bird.Nod >= 1.f) Bird.Nod = -1.f;
        }
        if (Bird.Pace > 0.f)
        {
            Bird.Pace -= Dt;
            Bird.At += Bird.V * Dt;
            Bird.Yaw = FMath::FixedTurn(Bird.Yaw, float(Bird.V.Rotation().Yaw), 540.f * Dt);
            Tilt = 5.f * FMath::Sin(Bird.Pace * 38.f);      // the head goes with every step
        }
        else if (Bird.Nod < 0.f && Now >= Bird.Next)
        {
            Bird.Next = Now + Dice.FRandRange(.35f, 1.5f);
            if (Dice.FRand() < .6f) Bird.Nod = 0.f;
            else
            {
                const FVector Back = Bird.Spot - Bird.At;
                const FVector Way = Back.SizeSquared2D() > FMath::Square(70.) ? Flat(Back) : FRotator(0., Bird.Yaw + Dice.FRandRange(-80.f, 80.f), 0.).Vector();
                Bird.V = Way * Dice.FRandRange(18.f, 32.f);
                Bird.Pace = Dice.FRandRange(.4f, .9f);
            }
        }
        Bird.Pitch = Tilt;
        Bird.Bank = 0.f;
        Bird.Fold = FMath::FInterpTo(Bird.Fold, 1.f, Dt, 9.f);
        Bird.Glide = 1.f;
        return;
    }
    case EBird::Up:
        Rate = Flock.bGull ? 5.f : 9.f;
        Wanted = Bird.Flees * (Flock.bGull ? 520. : 640.) + FVector(0., 0., Flock.bGull ? 430. : 520.);
        Grip = 5.;
        Tilt = 22.f;
        if (Now >= Bird.Next) { Bird.Is = EBird::Round; Bird.Next = Now + 2.; Bird.bGlides = false; }
        break;
    case EBird::Round:
    {
        const FVector Off = Bird.At - Flock.Above;
        const FVector Ahead = Flat(Off).RotateAngleAxis(25.f * Flock.Turn, FVector::UpVector);
        FVector To = Flock.Above + Ahead * Bird.Radius - Bird.At;
        To.Z = 0.;
        const double Lift = Flock.Above.Z + Bird.Height + 90. * FMath::Sin(Now * .5 + Bird.Radius) - Bird.At.Z;
        Wanted = To.GetSafeNormal() * (Flock.bGull ? 880. : 980.) + FVector(0., 0., FMath::Clamp(Lift, -260., 300.));
        Grip = Flock.bGull ? 1.6 : 2.4;
        if (Now >= Bird.Next)
        {
            Bird.bGlides = !Bird.bGlides;
            Bird.Next = Now + (Bird.bGlides ? Dice.FRandRange(1.f, 3.2f) : Dice.FRandRange(1.f, 2.f)) * (Flock.bGull ? 1.f : Bird.bGlides ? .35f : 1.f);
        }
        bGlides = Bird.bGlides && Lift < 220.;
        if (Flock.bLands && Bird.UpAt >= 0. && Now >= Bird.UpAt) { Bird.UpAt = -1.; Bird.Is = EBird::Down; }
        break;
    }
    case EBird::Down:
    {
        const FVector To = Bird.Spot - Bird.At;
        const double Far = To.Size(), Flat2 = To.Size2D();
        if (Far < 14. || Bird.At.Z < Bird.Spot.Z + 1.)
        {
            Bird.At = FVector(Bird.At.X, Bird.At.Y, Bird.Spot.Z);
            if (Flat2 > 150.) Bird.Spot = Bird.At;
            Bird.V = FVector::ZeroVector;
            Bird.Is = EBird::Ground;
            Bird.Pace = 0.f;
            Bird.Next = Now + Dice.FRandRange(.5f, 1.4f);
            return;
        }
        // It stays high until it is near, and sinks the last metres with its wings beating.
        const double Speed = FMath::Clamp(Far * 1.5, 90., 850.);
        FVector Aim = To;
        if (Flat2 > 600.) Aim.Z = FMath::Max(To.Z + Flat2 * .35, To.Z);
        Wanted = Aim.GetSafeNormal() * Speed;
        Grip = Far < 400. ? 7. : 2.6;
        bGlides = Far > 700.;
        Rate = Far < 700. ? 7.5f : Rate;
        Tilt = Far < 500. ? 24.f : 0.f;
        break;
    }
    }
    Bird.V = FMath::VInterpTo(Bird.V, Wanted, Dt, Grip);
    Bird.At += Bird.V * Dt;
    if (Bird.V.SizeSquared2D() > 400.) Bird.Yaw = FMath::FixedTurn(Bird.Yaw, float(Bird.V.Rotation().Yaw), 420.f * Dt);
    const float Turns = Dt > 1.e-4f ? FMath::FindDeltaAngleDegrees(Was, Bird.Yaw) / Dt : 0.f;
    Bird.Bank = FMath::FInterpTo(Bird.Bank, FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan(FMath::DegreesToRadians(Turns) * float(Bird.V.Size2D()) / 980.f)), -42.f, 42.f), Dt, 3.5f);
    Bird.Pitch = FMath::FInterpTo(Bird.Pitch, FMath::Clamp(float(Bird.V.Rotation().Pitch) * .45f, -25.f, 25.f) + Tilt, Dt, 6.f);
    Bird.Fold = FMath::FInterpTo(Bird.Fold, Folds, Dt, 12.f);
    Bird.Glide = FMath::FInterpTo(Bird.Glide, bGlides ? 1.f : 0.f, Dt, 4.f);
    Bird.Beat = FMath::Fmod(Bird.Beat + Rate * 2.f * UE_PI * Dt, 2.f * UE_PI);
}

void UPalmBirds::Put(const FFlock& Flock, const FBird& Bird, int32 Index, const FVector& From)
{
    const int32 First = Flock.bGull ? 0 : 3;
    // From fifty metres on a wing is thinner than a dot of the picture. At two hundred they are twice as large.
    const float Large = bPlumage && Flock.bGull ? 1.f + FMath::Clamp(float(FVector::Dist(Bird.At, From) - 5000.) / 15000.f, 0.f, 1.f) : 1.f;
    const FVector Scale(FMath::Max(.001f, Bird.Size * Bird.Grown * Large));
    const FQuat Turned = FRotator(Bird.Pitch, Bird.Yaw, Bird.Bank).Quaternion();
    // On the ground the belly is over the feet that nobody sees.
    const FVector At = Bird.At + FVector(0., 0., (Flock.bGull ? 7.5 : 6.) * Scale.X);
    const float Reach = Bird.Is == EBird::Up || Bird.Is == EBird::Down ? 58.f : Flock.bGull ? 36.f : 48.f;
    const float Open = FMath::DegreesToRadians(FMath::Lerp(FMath::Sin(Bird.Beat) * Reach + 8.f, 9.f, Bird.Glide));
    Swarms[First].At[Index] = FTransform(Turned, At, Scale);
    for (int32 Side = 0; Side < 2; ++Side)
    {
        const double Sign = Side ? 1. : -1.;
        const FQuat Spread(FVector::ForwardVector, Sign * Open);
        const FQuat Closed = FQuat(FVector::ForwardVector, -Sign * 1.15) * FQuat(FVector::UpVector, Sign * 1.45);
        const FVector Shoulder = Flock.bGull ? FVector(3., Sign * 4., 2.) : FVector(2., Sign * 3., 2.);
        const double Long = FMath::Lerp(1., .5, double(Bird.Fold));
        Swarms[First + 1 + Side].At[Index] = FTransform(Turned * FQuat::Slerp(Spread, Closed, Bird.Fold), At + Turned.RotateVector(Shoulder * Scale.X), Scale * FVector(1., Long, 1.));
    }
}

void UPalmBirds::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UWorld* const World = GetWorld();
    if (!bAsked)
    {
        bAsked = true;
        int32 Want = 1;
        if (FParse::Value(FCommandLine::Get(), TEXT("PalmBirds="), Want)) CVarBirds->Set(Want, ECVF_SetByCommandline);
    }
    if (!CVarBirds.GetValueOnGameThread())
    {
        if (Holder || bFailed) Clear();
        return;
    }
    if (bFailed || !PalmMap::Of(World).bLanes || !Black.Look(World)) return;
    const double Now = World->GetTimeSeconds();
    if (!bReady)
    {
        if (!Black.bNow && Began < 0.) Began = Now;
        if (!Black.bNow && Now < Began + 1.) return;
        bReady = Black.Build([this]() { return Build() || bFailed; }) && !bFailed;
        return;
    }
    if (Black.bNow) for (int32 F = 0; F < Flocks.Num(); ++F) if (!Flocks[F].bHome) Flocks[F].LookAt = Now + .3 * F;       // one after the other, from when he can see them
    if (Black.bNow || World->IsPaused()) return;
    if (!IsValid(Holder) || bPlumage != (CVarPlumage.GetValueOnGameThread() != 0)) { Clear(); return; }
    FEye View;
    if (!Eye(View)) return;

    const float Dt = FMath::Min(DeltaSeconds, .05f);
    if (Now >= WatchAt) { WatchAt = Now + .1; Watch(Now); }
    Turn = (Turn + 1) % Flocks.Num();
    Keep(Flocks[Turn], View, Now);          // one a frame

    bool bMoved[2] = {false, false};
    int32 Index[2] = {0, 0};
    for (int32 F = 0; F < Flocks.Num(); ++F)
    {
        FFlock& Flock = Flocks[F];
        const int32 Kind = Flock.bGull ? 0 : 1;
        const double Far = Flock.bHome ? FVector::Dist(Flock.Middle, View.At) : 1.e9;
        const bool bShow = Flock.bHome && (Flock.bGull ? Far < 22000. : Far < PigeonsSeen);
        const bool bThink = Far < 6000. || ((GFrameCounter + F) & 1);
        for (FBird& Bird : Flock.Birds)
        {
            const int32 I = Index[Kind]++;
            if (bShow)
            {
                // Far away they only go on as they were every other frame.
                if (bThink) Step(Flock, Bird, Far < 6000. ? Dt : FMath::Min(Dt * 2.f, .05f), Now);
                Put(Flock, Bird, I, View.At);
            }
            else if (Flock.bShown) for (int32 Part = 0; Part < 3; ++Part) Swarms[Kind * 3 + Part].Park(I);
        }
        if (bShow || Flock.bShown) bMoved[Kind] = true;
        Flock.bShown = bShow;
    }
    for (int32 S = 0; S < 6; ++S) if (bMoved[S / 3]) Swarms[S].Flush();
}

void UPalmBirds::Try(bool bGulls)
{
    FEye View;
    const APlayerController* const PC = GetWorld()->GetFirstPlayerController();
    const APawn* const Hero = PC ? PC->GetPawn() : nullptr;
    if (!bReady || !Hero || !Eye(View)) { UE_LOG(LogTemp, Display, TEXT("PALM_BIRDS try: not ready")); return; }
    FFlock& Flock = Flocks[bGulls ? 0 : FlocksOfEach];
    const FVector Ahead = Flat(PC->GetControlRotation().Vector());
    FVector Middle = Hero->GetActorLocation() + Ahead * (bGulls ? 4500. : 1200.);
    if (bGulls) Middle.Z = PalmBeachTraffic::RoadZ() + 15.;
    else if (!Floor(Middle, 100., 300., Middle)) { UE_LOG(LogTemp, Display, TEXT("PALM_BIRDS try: no flat ground ahead of him")); return; }
    FVector Above = Middle;
    double Best = FMath::Square(1500.);
    if (!bGulls) for (int32 Id = 0; Id < PalmBeachTraffic::LaneCount(); ++Id)
    {
        const ph::traffic::GraphLane& Lane = PalmBeachTraffic::Lane(Id);
        FVector A = PH::ToUE(Lane.a), B = PH::ToUE(Lane.b);
        A.Z = B.Z = Middle.Z;
        const FVector On = FMath::ClosestPointOnSegment(Middle, A, B);
        if (const double Off = FVector::DistSquared(On, Middle); Off < Best) { Best = Off; Above = On; }
    }
    Settle(Flock, Middle, Above, true);
    Flock.KeepUntil = GetWorld()->GetTimeSeconds() + 25.;
    UE_LOG(LogTemp, Display, TEXT("PALM_BIRDS try kind=%s at=(%.0f,%.0f,%.0f)"), bGulls ? TEXT("gull") : TEXT("pigeon"), Middle.X, Middle.Y, Middle.Z);
}

static FAutoConsoleCommandWithWorldAndArgs GPalmBirdsTryCommand(TEXT("palm.Birds.Try"),
    TEXT("gulls or pigeons: puts a flock in front of him at once, for a look at it."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        if (UPalmBirds* const Birds = World ? World->GetSubsystem<UPalmBirds>() : nullptr) Birds->Try(Args.Num() && Args[0].StartsWith(TEXT("g")));
    }));
