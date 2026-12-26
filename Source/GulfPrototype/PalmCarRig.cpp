#include "PalmCarRig.h"
#include "PalmCarSignals.h"
#include "Components/SceneComponent.h"
#include "PalmAuto.h"
#include "PalmCityState.h"
#include "PalmGreens.h"
#include "PalmShots.h"
#include "PalmVehicle.h"
#include "PalmVehicleCamera.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Engine/HitResult.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/Controller.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"

DEFINE_LOG_CATEGORY_STATIC(LogPalmCarRig, Log, All);

namespace PalmCarRig
{
using namespace PalmShots;
using PalmDriveRig::Between;
using PalmDriveRig::Smooth;
using PalmDriveRig::Soft;

namespace Grip
{
TAutoConsoleVariable<int32> CVarRig(TEXT("palm.Shots.Rig"), 1, TEXT("1 = a car is filmed by cameras that have a weight: by its front wheel a hand above the road, low behind it, far beside it with a long lens, before its nose, and from the kerb as it goes by. They are left behind when it leaps away, run on when it brakes, are outside in a bend before it is, and feel a second ahead for walls. 0 = as it was."));
TAutoConsoleVariable<float> CVarWeight(TEXT("palm.Shots.Rig.Weight"), 1.f, TEXT("With palm.Shots.Rig 1: how heavy those cameras are. 0 = screwed to the car, 2 = twice as late."));

const TCHAR* const Names[] = {TEXT("none"), TEXT("low"), TEXT("tail"), TEXT("side"), TEXT("front"), TEXT("pass")};
static_assert(UE_ARRAY_COUNT(Names) == int32(EMove::Count));

// How each of them hangs.
struct FStyle
{
    float Late;                 // seconds its frame is behind the nose of the car in a bend
    float Along, Across;        // 1/s: how stiff it hangs, along the way and across it
    float Loose;                // below 1 it swings past a little
    float Left, Runs;           // cm: so far it is left behind at most, and so far it runs on
    float Aim;                  // 1/s: how fast its head turns after him
    float Leans;                // degrees for each m/s2 sideways
    float Ball;                 // cm of room it needs all round
    float Clear;                // cm: never nearer to the body of the car than that
    float Rise;                 // cm it may go up to see him over something
    float Buzz;                 // degrees it trembles at full speed
    float Haste;                // how much of its way out it gives up in a second when it sees that there will be no room
};
constexpr FStyle Styles[] = {
    {.1f, 5.f, 5.f, 1.f, 0.f, 0.f, 8.f, 0.f, 12.f, 40.f, 0.f, 0.f, 1.f},
    {.09f, 5.2f, 6.f, .72f, 30.f, 26.f, 8.f, .12f, 12.f, 36.f, 0.f, .3f, 1.2f},
    {.4f, 2.1f, 2.4f, .72f, 185.f, 105.f, 5.5f, .27f, 17.f, 165.f, 90.f, .17f, .5f},
    {.5f, 1.45f, 1.7f, .78f, 190.f, 170.f, 4.5f, 0.f, 24.f, 380.f, 165.f, .03f, .02f},
    {.26f, 2.3f, 2.4f, .75f, 150.f, 150.f, 6.5f, .15f, 18.f, 215.f, 75.f, .12f, .5f},
    {.1f, 5.f, 5.f, 1.f, 0.f, 0.f, 8.f, 0.f, 20.f, 100.f, 0.f, 0.f, 1.f}};
static_assert(UE_ARRAY_COUNT(Styles) == int32(EMove::Count));

constexpr float Soons[] = {.2f, .45f, .7f, 1.f};        // so far ahead it feels for room, one of them a frame
constexpr double Steepest = .125;                       // the one beside him looks down on him by no more than this, seven degrees: from higher up there is nothing behind him but asphalt
constexpr double Inmost = 560.;                         // cm: so near it goes to stay on this side of what is parked

bool Drives(const APalmVehicle& Car) { return FMath::Abs(Car.GetSignedSpeed()) > 100.f; }
bool IsBike(const APalmVehicle& Car) { return Car.GetVehicleKind() == EPalmVehicleKind::Bike; }

FCollisionQueryParams But(const APalmVehicle& Car)
{
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmCarRig), false, &Car);
    Query.AddIgnoredActor(Car.GetDriverCharacter());
    return Query;
}

// A mast, a trunk, a post: on both sides of it the way is free, or somebody only stands there. Wide: cm that something may be wide besides and still be gone by in a moment.
bool Thin(const UWorld& World, const FHitResult& Met, const FVector& From, const FVector& To, float Ball, const FCollisionQueryParams& Query, double Wide)
{
    const FVector Way = (To - From).GetSafeNormal(), Aside = FVector(-Way.Y, Way.X, 0.).GetSafeNormal();
    if (Aside.IsNearlyZero()) return false;
    const double First = FMath::Max(0., Met.Distance - 90.), Last = FMath::Min(FVector::Dist(From, To), Met.Distance + 90.);
    const double Middle = 1.5 * ((Met.ImpactPoint - Met.Location) | Aside);         // it may only graze the arm: its own middle is further that way
    double Rest = Wide + 150.;
    for (const double Side : {-1., 1.})
    {
        bool bClear = false;
        for (const double Off : {75., 240., 420., 620.})
        {
            if (Off > Rest) break;
            FHitResult Hit;
            const FVector Beside = Aside * (Middle + Side * Off);
            bClear = !World.SweepSingleByChannel(Hit, From + Way * First + Beside, From + Way * Last + Beside, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(Ball), Query)
                || Cast<APalmVehicle>(Hit.GetActor()) || Cast<ACharacter>(Hit.GetActor());
            if (!bClear) continue;
            Rest -= Off;
            break;
        }
        if (!bClear) return false;
    }
    return true;
}

// Which part of the way from the car out to the lens is free. What only passes between the two is no wall: somebody on foot, and with a lens further off also a post
// or a car, unless the lens would be in it. What drives will be somewhere else by then. Near: cm before the lens in which a post is no longer let pass.
double Free(const UWorld& World, const FCollisionQueryParams& Query, const FVector& From, const FVector& To, float Ball, bool bFar, bool bLater, double Near = 110., double Wide = 0.)
{
    const double Long = FVector::Dist(From, To);
    if (Long < 5.) return 1.;
    const FVector Way = (To - From) / Long;
    FCollisionQueryParams Beyond = Query;
    double Past = 0.;                       // so far out it has looked already
    for (int32 Look = 0; Look < 7; ++Look)
    {
        FHitResult Hit;
        const FVector On = From + Way * Past;
        if (!World.SweepSingleByChannel(Hit, On, To, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(Ball), Beyond)) return 1.;
        const AActor* const It = Hit.GetActor();
        const APalmVehicle* const Car = Cast<APalmVehicle>(It);
        const UPrimitiveComponent* const Piece = Hit.GetComponent();
        const double Met = Past + Hit.Distance;
        const bool bPerson = Cast<ACharacter>(It) != nullptr, bAtLens = Car ? Piece && Piece->OverlapComponent(To, FQuat::Identity, FCollisionShape::MakeSphere(Ball + 14.f)) : Met > Long - Near;
        if (Car || bPerson)
        {
            if (!bPerson && !Hit.bStartPenetrating && !(bLater && Drives(*Car)) && (!bFar || bAtLens)) return FMath::Clamp((Met - 6.) / Long, 0., 1.);
            Beyond.AddIgnoredActor(It);
        }
        else if (Hit.bStartPenetrating)
        {
            // It begins in something, or the post is thicker than it looked: that one stays out of it, or a step further.
            if (Past > 0.) Past += 40.; else if (Piece) Beyond.AddIgnoredComponent(Piece); else return 1.;
        }
        else if (bFar && !bAtLens && Thin(World, Hit, On, To, Ball, Beyond, Wide)) Past = Met + 50.;       // and not all that is made of one piece with it
        else return FMath::Clamp((Met - 6.) / Long, 0., 1.);
        if (Past > Long - 5.) return 1.;
    }
    return bLater ? FMath::Clamp(Past / Long, 0., 1.) : 1.;         // so many things one behind the other are a hedge: no place for a picture
}

// What goes by before a long lens hides him for as long as it is wide: so many cm are a fifth of a second.
double Brief(const FSubject& Him) { return FMath::Min(620., Him.Going.Size2D() * .22); }

// There is something where the lens would be. Somebody on foot and what drives are gone again before anybody has seen it.
bool Inside(const UWorld& World, const FCollisionQueryParams& Query, const FVector& P, float Ball)
{
    const FCollisionShape Its = FCollisionShape::MakeSphere(Ball);
    if (!World.OverlapBlockingTestByChannel(P, FQuat::Identity, ECC_Visibility, Its, Query)) return false;
    TArray<FOverlapResult> Found;
    World.OverlapMultiByChannel(Found, P, FQuat::Identity, ECC_Visibility, Its, Query);
    for (const FOverlapResult& Each : Found)
    {
        const APalmVehicle* const Car = Each.bBlockingHit ? Cast<APalmVehicle>(Each.GetActor()) : nullptr;
        if (Each.bBlockingHit && !Cast<ACharacter>(Each.GetActor()) && (!Car || !Drives(*Car))) return true;
    }
    return false;
}

// Where the arm of it begins, in the frame of the car and from the road up: over the front wheel, the boot, the bonnet, or behind the glass on that side.
FVector Held(EMove Move, const FVector& Half, double Long, double Flank)
{
    switch (Move)
    {
    case EMove::Low: return FVector(FMath::Clamp(Long * .75, -.8 * Half.X, .8 * Half.X), Flank * Half.Y * .3, 62.);
    case EMove::Tail: return FVector(-Half.X * .5, 0., 82.);
    case EMove::Front: return FVector(Half.X * .5, 0., 82.);
    default: return FVector(0., Flank * Half.Y * .5, 96.);
    }
}

// The near edge of the wing can enter the letterbox just as the brakes
// load the front springs. Frame the swept volume, not the current flap:
// a short brake tap must not make the lens pulse. Only the framing of
// this car's tail shot changes. Keep the collision-tested eye and roll.
void FrameBrake(const APalmVehicle& Car, const FVector& Eye, FRotator& Aim, float& Lens)
{
    static const FName Optics(TEXT("PalmIntegratedOptics"));
    if (!Car.ActorHasTag(Optics) || Car.GetBodyKey() != TEXT("old:Scythe")) return;
    const FPalmCarLook Look = UPalmCarSignals::LookOf(Car);
    if (!Look.Root) return;

    // The flap spans X -236.27 .. -213.89, Y +/-81.28 and tops out at
    // Z 122.96 cm in the body frame. Include the rear undertray and both
    // contact patches, which stay on the road as the shell pitches.
    const FTransform& Shell = Look.Root->GetComponentTransform();
    // PalmVehicle sets the box 19 cm above the ground. Keep the
    // nominal tyre contact line independent of the sprung body.
    const double Drop = Car.GetHullExtentOld().Z + 19.;
    const FQuat Way = Aim.Quaternion();
    FVector Rays[8];
    for (int32 I = 0; I < 2; ++I)
    {
        const double Side = I ? 1. : -1.;
        Rays[4 * I] = Shell.TransformPosition(FVector(-237., Side * 82., 124.)) - Eye;
        Rays[4 * I + 1] = Shell.TransformPosition(FVector(-213., Side * 82., 124.)) - Eye;
        Rays[4 * I + 2] = Shell.TransformPosition(FVector(-218., Side * 89., 9.)) - Eye;
        Rays[4 * I + 3] = Car.GetActorTransform().TransformPosition(
            FVector(-138.33, Side * 92., -Drop)) - Eye;
    }

    // Keep the ends of the wing in the middle 89% of a 2.39:1 gate.
    // Leave the existing pan alone and ease in only near a frame edge.
    constexpr double SafeHeight = .89 / 2.39;
    const double Base = FMath::Tan(FMath::DegreesToRadians(.5 * Lens));
    double Top = 0., Bottom = 0.;
    for (const FVector& Ray : Rays)
    {
        const FVector P = Way.UnrotateVector(Ray);
        if (P.X < 50.) return;
        Top = FMath::Max(Top, P.Z / P.X);
        Bottom = FMath::Min(Bottom, P.Z / P.X);
    }
    if (Base <= 0.) return;
    const double Need = FMath::Max(Top, -Bottom) / SafeHeight;
    const double Blend = FMath::SmoothStep(.84 * Base, 1.11 * Base, Need);
    const double Reframe = .5 * FMath::RadiansToDegrees(FMath::Atan(Top) + FMath::Atan(Bottom));
    FRotator Protected = Aim;
    Protected.Pitch += Blend * FMath::Clamp(Reframe, -3.5, 3.5);

    const FQuat Final = Protected.Quaternion();
    double Fit = 0.;
    for (const FVector& Ray : Rays)
    {
        const FVector P = Final.UnrotateVector(Ray);
        if (P.X < 1.) return;
        Fit = FMath::Max(Fit, FMath::Max(FMath::Abs(P.Y) / .9, FMath::Abs(P.Z) / SafeHeight) / P.X);
    }
    // A rounded knee on the wider of the two fields avoids a hard change
    // of zoom rate as the camera runs up behind the car.
    Aim = Protected;
    const double Band = .065 * Base;
    const double D = Fit - Base;
    const float Previous = Lens;
    if (D > -Band)
    {
        const double Widen = D >= Band ? D : FMath::Square(D + Band) / (4. * Band);
        Lens = float(FMath::Min(84., 2. * FMath::RadiansToDegrees(FMath::Atan(Base + Widen))));
    }
    static const IConsoleVariable* const Trace = IConsoleManager::Get().FindConsoleVariable(TEXT("palm.Coach.Trace"));
    if (Trace && Trace->GetInt() != 0)
    {
        UE_LOG(LogPalmCarRig, Display, TEXT("PALM_RIG wing base=%.2f lens=%.2f before=%.3f framed=%.3f"),
            Previous, Lens, Need / Base, Fit / FMath::Tan(FMath::DegreesToRadians(.5 * Lens)));
    }
}

float Noise(float T) { return FMath::PerlinNoise1D(T); }
}
using namespace Grip;

bool IsOn() { return CVarRig.GetValueOnGameThread() != 0; }

const TCHAR* Name(EMove Move) { return Move < EMove::Count ? Names[int32(Move)] : Names[0]; }

EMove Named(const FString& Word)
{
    for (int32 I = 1; I < UE_ARRAY_COUNT(Names); ++I) if (Word == Names[I]) return EMove(I);
    return EMove::None;
}

bool Has(const FSubject& Him)
{
    const APalmVehicle* const Car = Him.bCar && IsOn() ? Cast<APalmVehicle>(Him.Who.Get()) : nullptr;
    return Car && (Car->GetVehicleKind() == EPalmVehicleKind::Car || IsBike(*Car));
}

void Offer(FPlan& Plan, EMove Move, const FSubject& Him, const FBefore& Before, double Hand, double Lead, bool bNamed)
{
    const APalmVehicle* const Car = Cast<APalmVehicle>(Him.Who.Get());
    if (!Car || Move == EMove::None) return;
    const UWorld& World = *Car->GetWorld();
    const FPalmCarStance Stance = FPalmCarStance::Of(*Car);
    const FVector H = Him.Half;
    const double Speed = Him.Going.Size2D();
    const auto Over = [&Him](double Z) { return Z - Him.Drop; };            // from his middle, for so much over the road
    const bool bBike = IsBike(*Car);
    const double Head = bBike ? 24. : 0.;           // a motorbike is small, and he sits on top of it: his head has to be in the picture
    const float Night = FMath::Clamp(PalmCity::Dark(&World), 0.f, 1.f);     // the lens is wide open then, and the lamps behind him swim
    const float Room = bBike ? 7.f : 0.f;
    const auto Put = [&](EKind Kind, int32 Size, double Side, int32 Which, const FVector& From, const FVector& To, const FVector& LookFrom, const FVector& LookTo, float FovFrom, float FovTo, float Blur, float InHand, float Calm, float Quick, float Likes)
    {
        FShot& Shot = Plan.Tries.AddDefaulted_GetRef();
        Shot.Kind = Kind; Shot.Car = Move; Shot.Size = Size; Shot.Flank = float(Side); Shot.Which = Which;
        Shot.From = From; Shot.To = To; Shot.LookFrom = LookFrom; Shot.LookTo = LookTo; Shot.FovFrom = FovFrom; Shot.FovTo = FovTo; Shot.Blur = Blur; Shot.Hand = InHand;
        Shot.Seconds = FMath::Lerp(Calm, Quick, FMath::Pow(FMath::Clamp(Him.Tense, 0.f, 1.f), .7f)) * FMath::FRandRange(.92f, 1.1f);
        Shot.Likes = Likes + (bNamed ? 0.f : FMath::FRandRange(-.5f, .5f));
    };
    double ThenYaw = Him.Yaw;
    const FVector Then = Him.Soon(Lead, &ThenYaw), Nose = FRotator(0., ThenYaw, 0.).Vector(), Wing(-Nose.Y, Nose.X, 0.);
    const FVector Way = Him.Moves() ? Him.Going.GetSafeNormal2D().RotateAngleAxis(FMath::FindDeltaAngleDegrees(Him.Yaw, ThenYaw), FVector::UpVector) : Nose, Right(-Way.Y, Way.X, 0.);

    for (const double Side : {Hand, -Hand})
    {
        if (Before.Wish * Side < 0.) continue;
        const double Flank = H.Y * Side;
        switch (Move)
        {
        case EMove::Low:
        {
            // By the front wheel, down the road; by the rear one, along the whole of its side; and from before the front one back at it. The lens stays level
            // with the road, so the car is seen to work on its springs.
            const double F = Stance.Front, R = Stance.Rear;
            Put(EKind::Low, 0, Side, 0, FVector(F - 205., Flank + 66. * Side, Over(27.)), FVector(F - 130., Flank + 80. * Side, Over(35.)), FVector(F + 240., Flank * .9, Over(46.)), FVector(F + 400., Flank * .7, Over(54.)),
                66.f, 60.f, .005f, .4f, 4.6f, 2.6f, bNamed ? 2.2f : .4f);
            Put(EKind::Low, 0, Side, 1, FVector(R - 190., Flank + 58. * Side, Over(26.)), FVector(R - 120., Flank + 74. * Side, Over(34.)), FVector(F + 60., Flank + 4. * Side, Over(48.)), FVector(F + 260., Flank * .8, Over(52.)),
                62.f, 58.f, .005f, .4f, 4.4f, 2.6f, bNamed ? .6f : 0.f);
            Put(EKind::Low, 0, Side, 2, FVector(F + 215., Flank + 92. * Side, Over(30.)), FVector(F + 150., Flank + 70. * Side, Over(37.)), FVector(F - 150., Flank * .75, Over(50.)), FVector(F - 230., Flank * .6, Over(56.)),
                58.f, 54.f, .0055f, .4f, 4.2f, 2.5f, 0.f);
            break;
        }
        case EMove::Tail:
            Put(EKind::Trail, 3, Side, 0, FVector(-H.X - 395., 122. * Side, Over(48.)), FVector(-H.X - 335., 80. * Side, Over(58.)), FVector(60., 0., Over(72. + Head)), FVector(200., 0., Over(78. + Head)), 50.f + Room, 62.f + Room, 0.f, .5f, 5.8f, 3.f, 0.f);
            break;
        case EMove::Side:
        {
            // As far away as the street lets it for as long as a picture lasts, or it would sit in a gap between two houses. The lens is as long as that asks for,
            // and one of them looks over the roofs of what is parked between.
            const FCollisionQueryParams Query = But(*Car);
            const FVector Lane(Then.X, Then.Y, Him.At.Z - Him.Drop + 170.);
            const auto Reach = [&](double On) { return 2400. * Free(World, Query, Lane + Way * On, Lane + Way * On + Right * Side * 2400., 24.f, true, true, 25., Brief(Him)); };
            double Away = Reach(0.);
            for (const double In : {.5, 1.1, 1.8, 2.6}) if (Away > 590.) Away = FMath::Min(Away, Reach(FMath::Max(200., Speed) * In));
            Away -= 70. + 80. * Between(800.f, 1300.f, float(Away));          // where there is room it keeps clear of doors, plants and signs along the wall
            if (Away < (bNamed ? 520. : 640.)) break;
            // One car that is parked between flies past before the lens, and that is good to look at. Where a row of them stands it goes along on this side of them. If that
            // is too near, it looks over their roofs from the beginning, or his wheels are never to be seen.
            int32 Stands = 0, Row = 0, Longest = 0;
            double Inner = Away;
            for (int32 Mark = 0; Mark < 9; ++Mark)
            {
                FHitResult Hit;
                const FVector To = Lane + Way * (Mark * FMath::Clamp(Speed * .3, 260., 460.)) - FVector(0., 0., 124.), Out = To + Right * Side * Away + FVector(0., 0., 66.);
                const auto Parked = [&](const FVector& A, const FVector& B)
                {
                    const APalmVehicle* const It = World.LineTraceSingleByChannel(Hit, A, B, ECC_Visibility, Query) ? Cast<APalmVehicle>(Hit.GetActor()) : nullptr;
                    return It && !Drives(*It);
                };
                if (!Parked(Out, To)) { Row = 0; continue; }
                ++Stands;
                Longest = FMath::Max(Longest, ++Row);
                Inner = Parked(To, Out) ? FMath::Min(Inner, Hit.Distance - 45.) : 0.;
            }
            bool bOver = Stands > 3 || Longest > 2;
            if (bOver && Inner >= Inmost + 40.) { Away = Inner; bOver = false; }
            const auto Lens = [&H, Away](double Fill) { return float(FMath::RadiansToDegrees(2. * FMath::Atan(H.X * Fill / (Away - H.Y)))); };
            const float Roomy = 1.4f * Between(700.f, 1700.f, float(Away));
            const double Tallest = 64. + Steepest * Away;
            if (bOver && Tallest < 205. && !bNamed) break;          // too near to see over them and keep the houses: the other side of him, or another picture
            // A low parallel dolly for the three club cars. Start at the rear
            // quarter, settle level with the printed doors. Never try to look
            // through parked cars. Keep the normal elevated options and all
            // of the side rig's visibility tests and spring travel.
            if (!bOver && Stands == 0 && !Him.bChased && Car->ActorHasTag(TEXT("Grid86")))
            {
                Put(EKind::Side, 1, Side, 2,
                    FVector(-H.X * .92, Away * Side, Over(78.)), FVector(H.X * .46, (Away - 38.) * Side, Over(56.)),
                    FVector(-24., .42 * Flank, Over(69.)), FVector(26., .5 * Flank, Over(66.)),
                    Lens(1.51), Lens(1.22), .0035f + .0015f * Night, .09f, 5.4f, 3.6f, Roomy + 1.85f);
            }
            for (const int32 High : {0, 1})
            {
                const double Tall = FMath::Min((bOver ? 232. : 112.) + (bOver ? 60. : 96.) * High, Tallest);
                Put(EKind::Side, 1, Side, High, FVector(-150., Away * Side, Over(Tall)), FVector(170., (Away - 40.) * Side, Over(Tall - 8.)), FVector(15., 0., Over(118. + .3 * Head)), FVector(10., 0., Over(122. + .3 * Head)), Lens(bBike ? 2.8 : 2.15), Lens(bBike ? 2.4 : 1.7),
                    .008f + .002f * Night, .16f, 5.8f, 3.f, Roomy + (High ? 0.f : .5f));      // he has the lower half: what he drives past is worth more than the road before him, and it begins with more of it
            }
            break;
        }
        case EMove::Front:
            Put(EKind::Nose, 2, Side, 0, FVector(H.X + 560., 185. * Side, Over(50.)), FVector(H.X + 420., 95. * Side, Over(66.)), FVector(H.X * .4, 0., Over(70. + Head)), FVector(H.X * .25, 0., Over(76. + Head)), 39.f + Room, 40.f + Room, .0065f + .002f * Night, .35f, 5.2f, 2.8f, 0.f);
            break;
        case EMove::Pass:
        {
            // Where he will be in two or three seconds, with the pedal as it is now.
            if (!Him.Moves()) break;
            const double Until = bNamed ? (Before.Left > 0. ? FMath::Clamp(.5 * Before.Left, 1.5, 3.) : 3.) : FMath::Lerp(2.6, 2., double(Him.Tense)), Gains = FMath::Clamp(Him.Push | Way, -150., 420.) * .8;
            const double Ahead = FMath::Clamp((Speed + Gains * Lead) * Until + .5 * Gains * Until * Until, 1400., 7500.);
            const FVector Beside = Then + Way * Ahead;
            const auto Stand = [&](const FVector& At, double Tall, int32 Which, float Likes)
            {
                const FVector P(At.X, At.Y, Him.At.Z - Him.Drop + Tall);
                Put(EKind::Tele, 4, Side, Which, P, P, FVector::ZeroVector, FVector::ZeroVector, 7.5f, 54.f, .01f + .003f * Night, .3f, float(Until) + 2.2f, float(Until) + 1.4f, Likes);
                Plan.Tries.Last().bWorld = true;
            };
            Stand(Beside + Right * Side * (H.Y + 205.), 44., 0, 1.1f);      // so near that the wind of it shakes the lens
            FVector Gutter;
            if (Kerbside(Beside, Right * Side, 190., 1500., Gutter))
            {
                Stand(Gutter, 54., 1, .5f);
                Stand(Gutter, 192., 2, 0.f);
            }
            break;
        }
        default: break;
        }
    }
}

bool Fits(const FSubject& Him, const FShot& Shot, const FVector& Base, double Yaw, const FVector& Eye, int32& Rays, FString& By)
{
    const APalmVehicle* const Car = Cast<APalmVehicle>(Him.Who.Get());
    if (!Car) return false;
    const UWorld& World = *Car->GetWorld();
    const FCollisionQueryParams Query = But(*Car);
    const bool bLow = Shot.Car == EMove::Low, bSide = Shot.Car == EMove::Side;
    const FVector Nose = FRotator(0., Yaw, 0.).Vector(), Arm = Held(Shot.Car, Him.Half, (Eye - Base) | Nose, Shot.Flank);
    const FVector From = Base + Nose * Arm.X + FVector(-Nose.Y, Nose.X, 0.) * Arm.Y + FVector(0., 0., Arm.Z - Him.Drop);
    Rays -= bSide ? 9 : 3;
    bool bFits = !Inside(World, Query, Eye, bLow ? 10.f : 17.f);
    // A kiosk between two of these places would hide him from the long one as well: it looks every quarter of a second, not quite evenly or it would step from
    // gap to gap of what stands in a row, and from the pavement, a kerb higher.
    for (const double In : {0., .21, .47, .7})
    {
        if (!bFits || (!bSide && In > 0.)) break;
        const FVector On = Him.Going * In;
        bFits = Free(World, Query, From + On, Eye + On + FVector(0., 0., bSide ? 16. : 0.), bLow ? 9.f : Styles[int32(Shot.Car)].Ball, !bLow, true, bSide ? 25. : 110., bSide ? Brief(Him) : 0.) > .9;
    }
    if (!bFits && By.IsEmpty()) By = TEXT("room");
    return bFits;
}

// So far away he is a few degrees wide. Whoever stands or strolls some steps before that lens is as wide, and goes on being that if he walks towards it or away from it.
float Veiled(const FSubject& Him, const FShot& Shot, double In, int32& Rays)
{
    const APalmVehicle* const Car = Cast<APalmVehicle>(Him.Who.Get());
    if (!Car) return 0.f;
    constexpr int32 Times = 6, Parts = 8;
    constexpr double Deep = 2600., Broad = 24.;     // cm: further out nobody is wide enough to hide a car; half of somebody
    const UWorld& World = *Car->GetWorld();
    const FCollisionQueryParams Query = But(*Car);
    const FVector Eye = Shot.From, First = (Him.Soon(In) - Eye).GetSafeNormal2D();
    if (First.IsNearlyZero()) return 0.f;
    TArray<FOverlapResult> Found;
    --Rays;
    World.OverlapMultiByObjectType(Found, Eye + First * (.5 * Deep), First.ToOrientationQuat(), FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeBox(FVector(.5 * Deep, 330., 150.)), Query);
    float Sum = 0.f;
    for (int32 I = 0; I < Times; ++I)
    {
        const double At = In + .15 + .35 * I;
        double Yaw = Him.Yaw;
        const FVector He = Him.Soon(At, &Yaw), To = (He - Eye) * FVector(1., 1., 0.);
        const double Off = To.Size();
        if (Off < 700.) break;                      // now he is as large as they are
        const FVector Way = To / Off, Wing(-Way.Y, Way.X, 0.), Nose = FRotator(0., Yaw, 0.).Vector();
        const double Half = Him.Half.X * FMath::Abs(Nose | Wing) + Him.Half.Y * FMath::Abs(Nose | Way);
        uint32 Hides = 0;
        for (const FOverlapResult& Each : Found)
        {
            const ACharacter* const One = Cast<ACharacter>(Each.GetActor());
            if (!One) continue;
            const FVector P = One->GetActorLocation() + One->GetVelocity() * At - Eye;
            const double Long = P | Way, Beside = P | Wing;
            if (Long < 60. || Long > Off - 200. || P.SizeSquared2D() < FMath::Square(130.)) continue;      // who is right at the lens is not drawn
            for (int32 K = 0; K < Parts; ++K)
                if (FMath::Abs(Half * ((K + .5) * 2. / Parts - 1.) * Long / Off - Beside) < Broad) Hides |= 1u << K;
        }
        float Part = float(FMath::CountBits(Hides)) / Parts;
        if (I % 2 == 0)
        {
            // What stands there for good: a post with its foot, a tree.
            for (const double Side : {-.7, .7})
            {
                FHitResult Hit;
                const FVector Sees = He + Wing * (Half * Side) + FVector(0., 0., 60. - Him.Drop);
                --Rays;
                if (World.LineTraceSingleByChannel(Hit, Eye, Sees, ECC_Visibility, Query) && !Cast<ACharacter>(Hit.GetActor()) && !Cast<APalmVehicle>(Hit.GetActor())
                    && FVector::Dist2D(Eye, Hit.ImpactPoint) < Off - 300.) Part = FMath::Max(Part, Part * .5f + .5f);
            }
        }
        Sum += Part;
    }
    return Sum / Times;
}

const TCHAR* FCrane::Tick(const FSubject& Him, const FShot& Shot, double Clock, FVector& OutAt, FRotator& OutWay, float& OutFov)
{
    const APalmVehicle* const Car = Cast<APalmVehicle>(Him.Who.Get());
    if (!Car) return TEXT("gone");
    const double Began = FPlatformTime::Seconds();
    const UWorld& World = *Car->GetWorld();
    const bool bFirst = Frame++ == 0;
    const float Dt = bFirst ? 0.f : FMath::Clamp(World.GetDeltaSeconds(), 0.f, .1f);
    const TCHAR* const Over = Shot.Car == EMove::Pass ? Stands(Him, *Car, World, Shot, Dt, bFirst, OutWay) : Goes(Him, *Car, World, Shot, Clock / FMath::Max(.1f, Shot.Seconds), Dt, bFirst, OutWay);
    if (Out > 2) Hidden += Dt;
    OutAt = Eye;
    OutFov = Fov;
    Cost += (FPlatformTime::Seconds() - Began) * 1000.;
    return Over;
}

const TCHAR* FCrane::Goes(const FSubject& Him, const APalmVehicle& Car, const UWorld& World, const FShot& Shot, double Part, float Dt, bool bFirst, FRotator& OutWay)
{
    const FStyle& Its = Styles[int32(Shot.Car)];
    const bool bLow = Shot.Car == EMove::Low, bTail = Shot.Car == EMove::Tail, bSide = Shot.Car == EMove::Side, bFront = Shot.Car == EMove::Front;
    const float Weight = FMath::Clamp(CVarWeight.GetValueOnGameThread(), 0.f, 2.f), Flank = Shot.Flank;
    const FPalmCarStance Stance = FPalmCarStance::Of(Car);
    const FCollisionQueryParams Query = But(Car);
    const FVector H = Him.Half, Nose = FRotator(0., Him.Yaw, 0.).Vector(), Wing(-Nose.Y, Nose.X, 0.);
    const double Speed = Him.Going.Size2D(), Forward = Him.Going | Nose, Ground = Him.At.Z - Him.Drop;
    const float Rush = float(FMath::Clamp(Speed / 2400., 0., 1.));
    const auto Draw = [Dt, bFirst](FSpring& Each, double Goal, float Rate, float Damping = 1.f) { if (bFirst) Each.Set(float(Goal)); else Each.To(float(Goal), Rate, Dt, Damping); };
    FHitResult Hit;

    // Where the road goes. What the front wheels ask for comes before the car turns, and who drives by himself has a line to follow; a swerve from lane to lane is no bend.
    const float Asks = float(.5 * Him.Turning + .5 * Stance.SteerRate) * Between(250.f, 900.f, float(Forward));
    Draw(Bend, Asks, 3.4f);
    float Bends = Asks * Bend.X > 0.f ? FMath::Sign(Asks) * FMath::Min(FMath::Abs(Asks), FMath::Abs(Bend.X)) : 0.f;
    const UPalmAuto* const Plays = Car.GetController() && Car.GetController()->IsPlayerController() ? UPalmAuto::Of(&World) : nullptr;
    Draw(Line, Plays ? Plays->Bends(Speed * .25, Speed * 1.35) / 1.1 : 0., 6.f);
    if (FMath::Abs(Line.X) > FMath::Abs(Bends)) Bends = Line.X;
    Bends = FMath::Clamp(Bends, -75.f, 75.f);

    // Its frame turns after the car, no faster than ninety-five degrees a second: a street that flies by quicker than that makes people sick.
    const double Slip = bTail && Forward > 300. ? FMath::Clamp(FMath::FindDeltaAngleDegrees(Him.Yaw, Him.Going.Rotation().Yaw), -40., 40.) * .55 * Between(300.f, 1000.f, float(Forward)) : 0.;
    const double Goal = Him.Yaw + Slip + (bTail || bFront ? Bends * .3 : 0.);        // it swings outwards before he turns, and has the bend before it
    if (bFirst)
    {
        Turn.V = float(FMath::Clamp(Him.Turning, -60., 60.));         // it has been turning with him all the time
        Yaw = FMath::UnwindDegrees(Goal - Turn.V * Its.Late);
    }
    else
    {
        const float Most = 95.f * Its.Late, Off = FMath::Clamp(float(FMath::FindDeltaAngleDegrees(Goal, Yaw)), -Most, Most);
        Turn.X = Off;
        Yaw = FMath::UnwindDegrees(Yaw + Turn.To(0.f, 2.f / Its.Late, Dt) - Off);
    }
    const FVector Fore = FRotator(0., Yaw, 0.).Vector(), Right(-Fore.Y, Fore.X, 0.);

    // Where it would like to be. In a bend outside, and there before the car is.
    const double P = .5 * FMath::Clamp(Part, 0., 1.5) + .5 * Smooth(0.f, 1.f, float(Part));
    FVector Want = FMath::Lerp(Shot.From, Shot.To, P);
    Want.Y *= Swap;
    if (bTail || bFront) Want.Y = FMath::Lerp(Want.Y, -FMath::Sign(Bends) * (bTail ? 165. : 215.), double(Smooth(9.f, 30.f, FMath::Abs(Bends))));
    const double Planned = FMath::Abs(Want.Y);
    if (bSide) Want.Y = FMath::Sign(Want.Y) * FMath::Max(420., Planned - Nearer);

    // Its weight: seen from the car it falls back as hard as the car leaps forward, and the spring pulls it after.
    const float Pulls = float(FMath::Clamp(Him.Push | Fore, -1250., 950.)), Pushes = float(FMath::Clamp(Him.Push | Right, -1100., 1100.));
    const auto Gives = [Weight](float Force, float Stiff, float Back, float On) { const float D = Weight * Force / (Stiff * Stiff); return Soft(D, D > 0.f ? Back : On); };
    const float LongTo = float(Want.X) - Gives(Pulls, Its.Along, Its.Left, Its.Runs), WideTo = float(Want.Y) - Gives(.5f * Pushes, Its.Across, .5f * Its.Left, .5f * Its.Left);
    Draw(Long, LongTo, Its.Along, Its.Loose);
    Draw(Wide, WideTo, Its.Across, Its.Loose);
    Draw(Tall, Want.Z + Him.Drop, 4.f);
    Draw(Road, Ground, FMath::Abs(Ground - Road.X) > 60. ? 30.f : 10.f);       // the bumps stay with the car
    Behind = FMath::Max(Behind, float(Want.X) - Long.X);
    On = FMath::Max(On, Long.X - float(Want.X));
    Aside = FMath::Max(Aside, FMath::Abs(Wide.X - float(Shot.From.Y)));

    // Never into his own flank, however he swings his tail.
    {
        const FVector Off = Fore * Long.X + Right * Wide.X;
        double X = Off | Nose, Y = Off | Wing;
        const double Flat = bLow || bSide ? H.Y + Its.Clear - Y * Flank : 0., End = bTail ? X + H.X + Its.Clear : bFront ? H.X + Its.Clear - X : 0.;
        if (Flat > 0.) { Y += Flat * Flank; Wide.V = 0.f; }
        if (End > 0.) { X += bTail ? -End : End; Long.V = 0.f; }
        if (Flat > 0. || End > 0.)
        {
            const FVector Now = Nose * X + Wing * Y;
            Long.X = float(Now | Fore);
            Wide.X = float(Now | Right);
        }
    }

    // The ground under the lens, a moment ahead: a kerb is a step, and it is up there before it comes to it.
    if (bFirst || Frame % 3 == 0)
    {
        const FVector Q = FVector(Him.At.X, Him.At.Y, 0.) + Fore * Long.X + Right * Wide.X + Him.Going * .1;
        const bool bGround = World.LineTraceSingleByObjectType(Hit, FVector(Q.X, Q.Y, Ground + 150.), FVector(Q.X, Q.Y, Ground - 130.), FCollisionObjectQueryParams(ECC_WorldStatic), Query) && !Hit.bStartPenetrating;
        const float Lies = bGround ? float(FMath::Clamp(Hit.ImpactPoint.Z - Ground, -130., 110.)) : 0.f;
        if (bFirst || FMath::Abs(Lies - Swept) < 45.f || ++Odd > 6) { Swept = Lies; Odd = 0; }         // a bin or a table under it is no ground
    }
    Draw(Floor, Swept, Swept > Floor.X ? 13.f : 6.f);

    // Where it is in so many seconds if nothing stands in its way, and where its arm is held then.
    const FVector Hold = Held(Shot.Car, H, Long.X, Flank);
    const double High = Road.X + Floor.X + Tall.X + Lift.X;
    const auto There = [&](double In, float Across, FVector& OutFrom)
    {
        double Faces = Him.Yaw;
        const FVector At = In > 0. ? Him.Soon(In, &Faces) : Him.At;
        const double Round = Yaw + FMath::FindDeltaAngleDegrees(Him.Yaw, Faces) * (1. - FMath::Exp(-In / FMath::Max(.06, double(Its.Late))));
        const FVector C = FRotator(0., Faces, 0.).Vector(), F = FRotator(0., Round, 0.).Vector();
        OutFrom = FVector(At.X, At.Y, Road.X + Hold.Z) + C * Hold.X + FVector(-C.Y, C.X, 0.) * Hold.Y;
        return FVector(At.X, At.Y, High) + F * (In > .6 ? LongTo : Long.X) + FVector(-F.Y, F.X, 0.) * Across;
    };
    FVector From, Likes = There(0., Wide.X, From);
    if (bSide && Inside(World, Query, FMath::Lerp(Likes, From, double(Short.X)), 16.f))
    {
        // Right in the way after all: half a step nearer, which nobody sees through so long a lens.
        Nearer += 60.f;
        Wide.X -= 60.f * FMath::Sign(Wide.X);
        Likes = There(0., Wide.X, From);
        ++Dodges;
    }
    const double Post = bSide ? 25. : 110., Widest = bSide ? Brief(Him) : 0.;             // the long one lets a post go by right before it; one that follows would run into it
    const double Now = Free(World, Query, From, Likes, Its.Ball, !bLow, false, Post, Widest);
    DodgeIn -= Dt;
    const int32 Rounds = bFirst && bSide ? 2 : 1;          // the long one looks between them as well before it begins: tables and parasols stand close
    for (int32 Look = bFirst ? Rounds * Looks : PalmCity::Now(&World).Late > .2f && Frame % 2 ? 0 : 1; Look > 0; --Look)
    {
        const int32 I = Next;
        Next = (Next + 1) % Looks;
        double In = Soons[I] + (Look > Looks ? .12 : 0.);
        // Not through what the car itself will stop at.
        const FVector Goes = (Him.Soon(In) - Him.At) * FVector(1., 1., 0.);
        if (const double Far = Goes.Size(); Far > 80. && World.LineTraceSingleByChannel(Hit, Him.At, Him.At + Goes, ECC_Visibility, Query) && !Cast<APalmVehicle>(Hit.GetActor())) In *= FMath::Max(0., Hit.Distance - 80.) / Far;
        FVector Arm;
        const float Across = In > .6 ? WideTo : Wide.X;
        const FVector Then = There(In, Across, Arm) + FVector(0., 0., bLow ? 14. : 0.);        // it will have come up the kerb by then
        Near[I] = FMath::Max(Rounds > 1 && Look <= Looks ? Near[I] : 0.f, float(1. - Free(World, Query, Arm, Then, Its.Ball + (bLow ? 0.f : 4.f), !bLow, true, Post, Widest)));
        if (Him.Greens && Him.Greens->In(Then, 10.)) Near[I] = FMath::Max(Near[I], bSide ? .25f : .4f);
        // A car that stands between, or where the lens will be: past it on this side while that is a few steps and not too near, or up before it hides him.
        const auto Avoids = [&](double Later)
        {
            FVector Door;
            const FVector Lens = There(Later, Across, Door);
            const bool bMet = World.LineTraceSingleByChannel(Hit, Door - FVector(0., 0., 50.), Lens, ECC_Visibility, Query) && Cast<APalmVehicle>(Hit.GetActor());
            const double Inner = bMet ? FMath::Abs(Hold.Y) + Hit.Distance - 45. : 0.;
            if (Inner < Inmost || FMath::Abs(Want.Y) - Inner > 380.) Shown = -1.f; else Nearer = FMath::Max(Nearer, float(Planned - Inner));
        };
        if (bSide && I > 1)
        {
            FVector Door;
            const auto Parked = [&](double When)
            {
                const FVector Lens = There(When, Across, Door);
                const APalmVehicle* const It = World.LineTraceSingleByChannel(Hit, Lens, Door - FVector(0., 0., 50.), ECC_Visibility, Query) ? Cast<APalmVehicle>(Hit.GetActor()) : nullptr;
                return It && !Drives(*It);
            };
            if (Parked(In + .5) && Parked(In + .5 + 620. / FMath::Max(400., Speed))) Avoids(In + .5);       // a row of them: a single one only flies past
        }
        if (bSide && I > 0 && DodgeIn <= 0.f && Near[I] < .06f)
        {
            // A trunk or a lamp on the very line it goes along: a step nearer for the rest of the picture. Over a car it goes up.
            FVector Unused;
            const FVector Before = There(FMath::Max(0., In - .3), Across, Unused);
            if (World.SweepSingleByChannel(Hit, Before, Then, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(26.f), Query) && !Hit.bStartPenetrating && !Cast<ACharacter>(Hit.GetActor()))
            {
                const APalmVehicle* const Other = Cast<APalmVehicle>(Hit.GetActor());
                if (!Other) Nearer += 125.f;
                else if (!Drives(*Other)) Avoids(In);
                DodgeIn = .4f;
                ++Dodges;
            }
        }
    }

    // It gives way little by little to what will be there in a moment, and comes out again slowly once there is room. The wall has the last word.
    double Give = 1. - Now;
    for (int32 I = 0; I < Looks; ++I) Give = FMath::Max(Give, double((bSide ? FMath::Min(.25f, Near[I]) : Near[I]) - Its.Haste * FMath::Max(0.f, Soons[I] - .12f)));
    if (bFirst) Short.Set(float(Give));
    else if (Give > Short.X - .01) { Freed = 0.f; Short.To(float(Give), 9.f, Dt); }
    else if ((Freed += Dt) > .35f) Short.To(float(Give), 1.5f, Dt);
    else Short.Coast(9.f, Dt);
    const bool bWalled = bSide && FMath::Max3(Near[1], Near[2], bFirst ? Near[3] : 0.f) > .25f;        // a house stands further out there, or something that would hide him too long: the next picture, and no leap to before it
    const bool bJumps = !bFirst && (1. - Now - Short.X) * FVector::Dist(From, Likes) > 70.;          // rather a cut than that
    Short.X = FMath::Clamp(FMath::Max(Short.X, float(1. - Now)), 0.f, bLow ? .4f : .92f);      // the one by the wheel would soon be in the door
    Pressed = FMath::Max(Pressed, Short.X);
    if ((bTail || bFront) && !bFirst && (SwapIn -= Dt) <= 0.f && Short.X > .22f)
    {
        // There may be room on the other side of him: over to there, behind him or before him.
        SwapIn = .3f;
        FVector Arm;
        const FVector Other = There(0., -Wide.X, Arm);
        if (Free(World, Query, Arm, Other, Its.Ball, true, false) > 1. - Short.X + .3) { Swap = -Swap; SwapIn = 1.8f; ++Swaps; }
    }

    // The road under his wheels comes through a little.
    if (!bFirst) Bump.V += FMath::Clamp(Stance.Bounce - Bounce, -5.f, 5.f) * (bLow ? 10.f : bSide ? 0.f : 6.f) * Weight;
    Bounce = Stance.Bounce;
    Bump.To(0.f, 19.f, Dt, .4f);
    Eye = FMath::Lerp(Likes, From, double(Short.X));
    if (bTail || bFront) Eye.Z += 105. * Smooth(.3f, .7f, Short.X);
    Eye.Z = FMath::Max(Eye.Z + Bump.X, double(Road.X + Floor.X) + (bLow ? 15. : 28.));

    // Is he to be seen? Nose, tail, roof and two wheels, one of them a frame, and two while something is before him. It goes up to look over it.
    if (!bLow)
    {
        const FVector Seen[Points] = {Nose * (H.X * .84) + FVector(0., 0., 58.), Nose * (-H.X * .84) + FVector(0., 0., 64.), FVector(0., 0., 2. * H.Z - 14.),
            Nose * Stance.Front + Wing * (H.Y * Flank) + FVector(0., 0., 38.), Nose * Stance.Rear + Wing * (H.Y * Flank) + FVector(0., 0., 38.)};
        const auto Watch = [&](int32 Count)
        {
            for (; Count > 0; --Count)
            {
                const FVector To = FVector(Him.At.X, Him.At.Y, Ground) + Seen[Point];
                const bool bHit = World.LineTraceSingleByChannel(Hit, Eye, To, ECC_Visibility, Query) && !Cast<ACharacter>(Hit.GetActor());        // who walks by is soon gone
                const bool bCovers = bHit || (Him.Greens && Him.Greens->Hide(Eye, To) >= 1.f);
                Cover = bCovers ? Cover | (1u << Point) : Cover & ~(1u << Point);
                Point = (Point + 1) % Points;
            }
            Out = FMath::CountBits(Cover);
        };
        // Not up into a parasol or an awning, there or in a moment.
        const auto Roof = [&](const FVector& At, float Up)
        {
            return World.SweepSingleByChannel(Hit, At, At + Him.Going * .5 + FVector(0., 0., Up), FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(24.f), Query) && !Cast<ACharacter>(Hit.GetActor());
        };
        Watch(bFirst ? Points : Cover ? 2 : 1);
        const float Rise = !bSide ? Its.Rise : float(FMath::Clamp(64. + Steepest * FVector::Dist2D(Eye, Him.At) - Floor.X - Tall.X, 0., double(Its.Rise)));
        if (bFirst)
        {
            Shown = 2.f;
            if (Out > 1 && !Roof(Eye + FVector(0., 0., Rise), 0.) && Free(World, Query, From, Eye + FVector(0., 0., Rise), Its.Ball, true, false, Post, Widest) > .95)
            {
                Lift.Set(Rise);             // then it begins up there
                Eye.Z += Rise;
                Shown = 0.f;
                Watch(Points);
            }
        }
        else
        {
            Unseen = Out > 2 ? Unseen + Dt : FMath::Max(0.f, Unseen - (bSide ? 1.f : 2.f) * Dt);         // the gaps in a row of cars are no picture either
            Shown = Out > 1 ? 0.f : Shown + Dt;
            const bool bUp = (bSide ? Unseen > .24f : Out > 1) || Shown < 0.f || (Lift.X > 4.f && Shown < 1.3f);
            Lift.To(!bUp ? 0.f : Rise - Lift.X > 8.f && Roof(Eye, Rise - Lift.X) ? FMath::Min(Lift.X, Rise) : Rise, bUp ? 3.6f : 1.1f, Dt);
        }
    }

    // The head: it turns after him, is a little late, and looks into the bend. When he brakes and comes near, the one behind him looks at the middle of his tail, or half of that would be out of the picture.
    const double Gap = FMath::Max(60., FMath::Abs((Eye - Him.At) | Nose) - H.X);
    FVector Sees = FMath::Lerp(Shot.LookFrom, Shot.LookTo, P);
    if (bTail) Sees.X -= (Sees.X + H.X) * Smooth(330.f, 210.f, float(Gap));
    const FVector Middle(Him.At.X, Him.At.Y, Road.X + Him.Drop);
    const double Apart = FMath::Max(100., FVector::Dist2D(Eye, Him.At)), Meant = FMath::Max(100., FMath::Abs(FMath::Lerp(Shot.From.Y, Shot.To.Y, P)));
    const double Half = FMath::Tan(FMath::DegreesToRadians(FMath::Lerp(double(Shot.FovFrom), double(Shot.FovTo), P) * .5)) * Meant;       // of what the long one shows across, at the car
    const FVector Aims = Middle + FRotator(0., bLow ? Yaw : Him.Yaw, 0.).RotateVector(Sees) + (bSide && Forward > 200. ? Nose * (Half * .1) : FVector::ZeroVector);      // more room before him than behind
    const FRotator To = (Aims - Eye).Rotation();
    const float Into = bTail ? Soft(Bends * .36f, 12.f) : bLow && Shot.Which < 2 ? Soft(Bends * .3f, 9.f) : 0.f, Round = float(FMath::FindDeltaAngleDegrees(Yaw, To.Yaw)) + Into;
    Draw(Pan, bFirst ? Round : Pan.X + FMath::FindDeltaAngleDegrees(Pan.X, Round), Its.Aim, .85f);
    Draw(Tilt, To.Pitch, Its.Aim, .9f);
    if (!bLow)
    {
        const float Off = float(FMath::FindDeltaAngleDegrees(To.Yaw, Yaw + Pan.X)), Most = Fov * (bFront ? .14f : bTail ? .22f : .28f);        // he may slip to the side of the picture, and never out of it
        if (!bFirst && FMath::Abs(Off) > Most) Pan.X -= Off - FMath::Sign(Off) * Most;
    }
    Away = bLow ? FVector::Dist(Eye, Middle + Nose * (Shot.Which == 1 ? Stance.Rear : Stance.Front) + Wing * (H.Y * Flank) + FVector(0., 0., 36. - Him.Drop)) : FVector::Dist(Eye, Aims);

    // The lens. The long one keeps him as large as he is, however near it has to come; the one behind him opens as he puts his foot down.
    const double Least = bTail || bFront ? FMath::RadiansToDegrees(2. * FMath::Atan(H.Y / (.6 * Gap))) : 0.;     // three fifths of the picture are his, never more
    const double Fits = bSide ? FMath::RadiansToDegrees(2. * FMath::Atan(Half / Apart)) : bTail ? FMath::Lerp(Shot.FovFrom, Shot.FovTo, Rush) + 4.f * Soft(Pulls / 600.f, 1.f) * Weight + 14.f * Short.X
        : FMath::Lerp(double(Shot.FovFrom), double(Shot.FovTo), P) + (bLow ? 3.f * Rush : 10.f * Short.X);
    Draw(Zoom, FMath::Clamp(FMath::Max(Fits, Least), 8., 84.), bSide ? 5.f : 4.f);
    Fov = Zoom.X;
    Draw(Lean, FMath::Clamp(Pushes * .01f * Its.Leans * Weight, -3.2f, 3.2f), 4.5f);
    const float T = float(FMath::Fmod(World.GetTimeSeconds(), 4096.)), Much = Its.Buzz * Rush * Rush * FMath::Clamp(Fov / 50.f, .15f, 1.3f);
    OutWay = FRotator(Tilt.X + (Noise(T * 13.f + 3.1f) + .15f * Bump.X) * Much, FMath::UnwindDegrees(Yaw + Pan.X + Noise(T * 11.f + 57.3f) * .7f * Much), Lean.X + Noise(T * 9.f + 91.7f) * .8f * Much);

    if (bTail) FrameBrake(Car, Eye, OutWay, Fov);

    if (bFirst) return Out > 2 ? TEXT("hidden") : bWalled || Short.X > (bLow ? .2f : .34f) || (bSide && Apart < 500.) ? TEXT("wall") : nullptr;
    Tight = Short.X > (bLow ? .33f : .62f) || (bSide && Apart < 420.) ? Tight + Dt : 0.f;
    return bWalled || bJumps || Tight > (bLow ? .06f : .25f) ? TEXT("wall") : Unseen > (bSide ? .5f : .3f) ? TEXT("hidden") : nullptr;
}

const TCHAR* FCrane::Stands(const FSubject& Him, const APalmVehicle& Car, const UWorld& World, const FShot& Shot, float Dt, bool bFirst, FRotator& OutWay)
{
    const double Speed = Him.Going.Size2D(), Ground = Him.At.Z - Him.Drop;
    const FVector Nose = FRotator(0., Him.Yaw, 0.).Vector(), Way = Him.Moves() ? Him.Going.GetSafeNormal2D() : Nose;
    Eye = Shot.From;
    const double Past = (Him.At - Eye) | Way;           // cm since he was beside it
    const bool bBike = IsBike(Car);
    FVector Goal = FVector(Him.At.X, Him.At.Y, Ground + (bBike ? 86. : 64.)) + Him.Going * (.05 * FMath::Clamp(-Past / 700., 0., 1.));      // a little before him while he comes
    // How much of him is to be seen from there, from side to side; in the end that is half of the picture.
    const auto Broad = [&](const FVector& At)
    {
        const FVector Flat = (At - Eye).GetSafeNormal2D();
        return FMath::Max(bBike ? 140. : 0., Him.Half.X * FMath::Abs(FVector::CrossProduct(Flat, Nose).Z) + Him.Half.Y * FMath::Abs(Flat | Nose));
    };
    const FVector Heart = Goal;
    const double High = (bFirst ? Broad(Goal) / .52 : FVector::Dist(Eye, Goal) * FMath::Tan(FMath::DegreesToRadians(Fov * .5))) / 2.39;      // half of the picture from top to bottom, there where he is
    if (!bBike) Goal.Z += FMath::Clamp(High - 78., 0., .3 * High);         // he is below the middle where there is room for that: the houses behind him are worth more than the road before him
    const FRotator To = (Goal - Eye).Rotation();
    Away = FMath::Max(60., FVector::Dist(Eye, Goal));

    // Whoever holds it has a weight to turn: he follows with ease from afar, is late when the car shoots past, and swings on a little once he has it again.
    if (bFirst) { Saw = Goal; PanAt = WasYaw = To.Yaw; TiltAt = WasPitch = To.Pitch; }
    else if (Dt > 0.f)
    {
        const int32 Steps = FMath::Clamp(FMath::CeilToInt(Dt * 240.f - .01f), 1, 32);
        const double Each = double(Dt) / Steps;
        for (int32 I = 1; I <= Steps; ++I)
        {
            const FRotator R = (FMath::Lerp(Saw, Goal, double(I) / Steps) - Eye).Rotation();
            const double Turns = FMath::FindDeltaAngleDegrees(WasYaw, R.Yaw) / Each, Rises = (R.Pitch - WasPitch) / Each;
            PanGoes = FMath::Clamp(PanGoes + FMath::Clamp(110. * FMath::FindDeltaAngleDegrees(PanAt, R.Yaw) + 17. * (Turns - PanGoes), -1500., 1500.) * Each, -340., 340.);
            PanAt = FMath::UnwindDegrees(PanAt + PanGoes * Each);
            TiltGoes += FMath::Clamp(110. * (R.Pitch - TiltAt) + 17. * (Rises - TiltGoes), -700., 700.) * Each;
            TiltAt += TiltGoes * Each;
            WasYaw = R.Yaw;
            WasPitch = R.Pitch;
        }
        Saw = Goal;
        const double Off = FMath::FindDeltaAngleDegrees(To.Yaw, PanAt), Most = .56 * Fov;       // a part of him is always there
        if (FMath::Abs(Off) > Most) PanAt = FMath::UnwindDegrees(PanAt - (Off - FMath::Sign(Off) * Most));
        Aside = FMath::Max(Aside, float(FMath::Abs(Off)));
    }

    // It opens as he comes and closes again behind him, by the share of the picture he has. In parts of itself, so that near and far it goes alike. Whoever turns
    // the ring sees him come: for what he will need in a moment, or his tail is cut off as he shoots past.
    const auto Opens = [&](const FVector& At) { return 2. * FMath::Atan(Broad(At) / .52 / FMath::Max(60., FVector::Dist(Eye, At))); };
    double Angle = Opens(Goal);
    if (Past < 0.) for (const double In : {.14, .28}) Angle = FMath::Max(Angle, Opens(Goal + Him.Going * FMath::Min(In, -Past / FMath::Max(100., Speed))));
    const float Fits = FMath::Loge(FMath::Clamp(float(FMath::RadiansToDegrees(Angle)), Shot.FovFrom, Shot.FovTo));
    if (bFirst) Zoom.Set(Fits); else Zoom.To(Fits, Fits > Zoom.X ? 5.f : 1.9f, Dt);
    Fov = FMath::Exp(Zoom.X);

    // The wind of it.
    if (Past > 0. && Gone < 0.) { Gone = 0.; Jolt.V += 34.f * Shot.Flank * float(FMath::Clamp(Speed / 2200., 0., 1.3) * FMath::Clamp(420. / Away, 0., 1.)); }
    else if (Gone >= 0.) Gone += Dt;
    Jolt.To(0.f, 21.f, Dt, .32f);
    const float T = float(FMath::Fmod(World.GetTimeSeconds(), 4096.)), Close = float(FMath::Square(FMath::Clamp(1. - Away / 1400., 0., 1.)) * FMath::Clamp(Speed / 2000., 0., 1.2));
    OutWay = FRotator(TiltAt + Noise(T * 17.f + 7.7f) * .55f * Close + .5f * Jolt.X, PanAt + Noise(T * 15.f + 41.3f) * .4f * Close, Jolt.X + Noise(T * 12.f + 83.9f) * .5f * Close);

    if (bFirst || Frame % 3 == 0)
    {
        FHitResult Hit;
        const FVector Sees = Heart + FVector(0., 0., Point++ % 2 ? 50. : 0.);
        const bool bHit = World.LineTraceSingleByChannel(Hit, Eye, Sees, ECC_Visibility, But(Car));
        const ACharacter* const One = bHit ? Cast<ACharacter>(Hit.GetActor()) : nullptr;
        bFolk = One && FVector::DistSquared2D(Eye, One->GetActorLocation()) > FMath::Square(130.);
        Out = (bHit && !One) || (Him.Greens && Him.Greens->Hide(Eye, Sees) >= 1.f) ? 3 : 0;
    }
    Folk = bFolk ? Folk + Dt : FMath::Max(0.f, Folk - Dt);          // who crosses the picture is gone in a moment, and who walks along it is not
    Unseen = Out ? Unseen + Dt : FMath::Max(0.f, Unseen - 2.f * Dt);
    if (bFirst) return Out ? TEXT("hidden") : nullptr;
    Shown = Speed < 150. && Past < -500. ? Shown + Dt : 0.f;
    return Unseen > .3f || Folk > 1.4f ? TEXT("hidden") : Past > 4400. || Shown > 1.5f ? TEXT("passed") : Away > 12000. ? TEXT("far") : nullptr;
}

void FCrane::Say(const FShot& Shot, double Clock, const TCHAR* Why) const
{
    const TCHAR* const Side = Shot.Flank > 0.f ? TEXT("right") : TEXT("left");
    if (!Why)
    {
        UE_LOG(LogPalmCarRig, Display, TEXT("PALM_RIG cut move=%s side=%s which=%d m=%.1f fov=%.1f s=%.1f short=%.2f"), Name(Shot.Car), Side, Shot.Which, Away * .01, Fov, Shot.Seconds, Short.X);
        return;
    }
    UE_LOG(LogPalmCarRig, Display, TEXT("PALM_RIG end move=%s side=%s which=%d s=%.1f why=%s left_cm=%.0f runs_cm=%.0f aside=%.0f short=%.2f hidden_s=%.2f dodges=%d swaps=%d ms=%.3f"), Name(Shot.Car), Side, Shot.Which, Clock, Why,
        Behind, On, Aside, Pressed, Hidden, Dodges, Swaps, Cost / FMath::Max(1, Frame));
}
}
