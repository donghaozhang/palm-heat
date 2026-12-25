#include "PalmShots.h"
#include "PalmCityState.h"
#include "PalmGreens.h"
#include "PalmMapBeachTraffic.h"
#include "PalmVehicle.h"
#include "PalmVehicleCamera.h"
#include "CollisionQueryParams.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "HAL/IConsoleManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogPalmShots, Log, All);

namespace
{
using namespace PalmShots;

TAutoConsoleVariable<int32> CVarSay(TEXT("palm.Shots.Say"), 0, TEXT("1 = writes to the log how good each place for the film camera was. 0 = only the one it takes."));

TAutoConsoleVariable<int32> CVarFlow(TEXT("palm.Shots.Flow"), 1, TEXT("1 = a place for the film camera is judged by where the other cars will be by then, and there are more places for one who drives slowly. 0 = by where they are now."));

const TCHAR* const Names[] = {TEXT("kerb"), TEXT("tele"), TEXT("low"), TEXT("nose"), TEXT("crane"), TEXT("shoulder"), TEXT("push"), TEXT("orbit"), TEXT("drone"), TEXT("mount"), TEXT("wide"),
    TEXT("side"), TEXT("trail"), TEXT("both"), TEXT("over"), TEXT("alone"), TEXT("door"), TEXT("path")};
static_assert(UE_ARRAY_COUNT(Names) == int32(EKind::Count));

TAutoConsoleVariable<int32> CVarMount(TEXT("palm.Shots.Mount"), 1, TEXT("1 = one of the film cameras is screwed to the side of his car, low by the rear wheel, or over the bonnet with the street behind him. 0 = there is none."));

TAutoConsoleVariable<int32> CVarWide(TEXT("palm.Shots.Wide"), 1, TEXT("1 = now and then a wide picture of the whole street with the sky over it, and him small in it; the crane looks on into the street, and at night nobody looks straight down. 0 = none of that."));

TAutoConsoleVariable<int32> CVarCalm(TEXT("palm.Shots.Calm"), 1, TEXT("1 = no cut to a poor picture that would be over in a second; in a bend a place is judged by where he will be round it; and what comes for a moment before a camera far off does not pull it to him. 0 = any picture will do."));

TAutoConsoleVariable<int32> CVarWeight(TEXT("palm.Shots.Weight"), 1, TEXT("1 = the film cameras that go along with a car and are none of palm.Shots.Rig have a weight, too: they fall behind, run up and swing out, and go round a wall before it is in the way. 0 = tied to it, as before."));
TAutoConsoleVariable<float> CVarHidden(TEXT("palm.Shots.Hidden"), .35f, TEXT("So many seconds somebody may stand or walk before him until there is another picture, and none begins with him hidden, not by his own back either when two talk. 0 = as it was: up to a second, and from the start."));

TAutoConsoleVariable<int32> CVarBeats(TEXT("palm.Shots.Beats"), 1, TEXT("1 = a car that sets off is seen from a wheel or from before its lamps, a car that has been stopped by a blow from before its bonnet; who runs away sets off at the height of the lens, comes towards it and past it, is seen once from the ground with those who are after him, and not from behind twice; who hides from them is seen in the face until he moves; and no picture is shorter than 1.4 seconds or goes on without him. 0 = as before."));

TAutoConsoleVariable<int32> CVarLeaves(TEXT("palm.Shots.Leaves"), 1, TEXT("1 = the crane, the drone and the picture of the whole street keep out of the crowns of the palms along the pavement: they take the other side or the middle of the road, go round one, and give way to another picture before the leaves have a quarter of it. 0 = only what is right before the lens counts."));

constexpr double LeafFar = 900.;        // cm: what grows further off than that belongs to the street
constexpr int32 Samples = 5;            // along the way of the camera; each is looked at for the view of him and for room
constexpr float CutsMost = 8.6f;        // what a place can have on top of its promise: the five, the street behind him and the luck

FCollisionQueryParams Without(const AActor* Him)
{
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmShots), false, Him);
    if (const APalmVehicle* const Ride = Cast<APalmVehicle>(Him)) Query.AddIgnoredActor(Ride->GetDriverCharacter());
    return Query;
}

FVector Turned(double Yaw, const FVector& Local) { return FRotator(0., Yaw, 0.).RotateVector(Local); }
double Ease(double T) { const double X = FMath::Clamp(T, 0., 1.); return X * X * (3. - 2. * X); }

// A way of its own is already under way when the picture begins, and still is when it ends.
double Along(const FShot& Shot, double Part)
{
    if (Shot.Size != INDEX_NONE) return .55 * FMath::Clamp(Part, 0., 1.6) + .45 * Ease(Part);       // nor does it stand still when it lasts a little longer than it should
    return Shot.Kind == EKind::Path ? .55 * FMath::Clamp(Part, 0., 1.) + .45 * Ease(Part) : Ease(Part);
}

FVector Place(const FShot& Shot, const FVector& Base, double Yaw, double Part)
{
    const FVector P = FMath::Lerp(Shot.From, Shot.To, Along(Shot, Part));
    if (Shot.bWorld) return P;
    if (Shot.Kind == EKind::Orbit) return Base + Turned(Yaw + P.Y, FVector(P.X, 0., 0.)) + FVector(0., 0., P.Z);
    return Base + Turned(Yaw, P);
}

bool FromAbove(EKind Kind) { return Kind == EKind::Crane || Kind == EKind::Drone || Kind == EKind::Wide || Kind == EKind::Orbit; }

float LeavesAt(const FSubject& Him, const FVector& Eye, const FVector& Goal, double Fov)
{
    return Him.Greens->Veil(Eye, (Goal - Eye).GetSafeNormal(), FMath::Tan(FMath::DegreesToRadians(Fov * .5)), LeafFar);
}

// Which part of a picture from above the crowns near its lens take, all along its way: on the average, and the worst of it counts as well.
float LeavesOf(const FSubject& Him, const FShot& Shot, double Lead)
{
    constexpr int32 Looks = 8;
    const double Lasts = FMath::Min(4.5, double(Shot.Seconds));
    float Sum = 0.f, Worst = 0.f;
    for (int32 I = 0; I < Looks; ++I)
    {
        const double In = Lasts * I / (Looks - 1), Part = In / FMath::Max(.1f, Shot.Seconds);
        double Yaw = Him.Yaw;
        const FVector Base = Him.Soon(Lead + In, &Yaw), Look = FMath::Lerp(Shot.LookFrom, Shot.LookTo, Along(Shot, Part));
        const float Now = LeavesAt(Him, Place(Shot, Base, Yaw, Part), Look.IsZero() ? Base + Him.Heart() - Him.At : Base + Turned(Yaw, Look), Shot.FovFrom);
        Sum += Now / Looks;
        Worst = FMath::Max(Worst, Now);
    }
    return Sum * .6f + Worst * .4f;
}

FVector Speed(const APalmVehicle& Car) { return Car.GetActorForwardVector() * Car.GetSignedSpeed(); }

// Whoever stands right before the lens is left out of the picture, unless it is as near to the one it films (APalmController::UpdateHiddenComponents). He hides nobody.
bool Drawn(const ACharacter& Person, const FVector& Eye, const FVector& He)
{
    const FVector Away = Eye - Person.GetActorLocation();
    return Away.SizeSquared2D() > FMath::Square(130.) || FMath::Abs(Away.Z) > Person.GetSimpleCollisionHalfHeight() + 25. || FVector::DistSquared(Eye, He) < FMath::Square(190.);
}

// Is there room, and does it see him, in so many seconds? What drives now will not be there by then, but those who drive with him still will be round him.
// bPeople: who stands in between has his back in the picture for as long as it lasts, and who only walks by has not.
bool Clear(const UWorld& World, const FCollisionQueryParams& Query, const FVector& Eye, const FVector& Heart, const FVector& He, float Ball, const FVector& Going, double In, int32& Rays, FString& By, bool bPeople)
{
    const auto Blames = [&By](const AActor* It) { if (By.IsEmpty()) By = GetNameSafe(It); return false; };
    Rays -= 2;
    const bool bFlow = CVarFlow.GetValueOnGameThread() != 0;
    const FCollisionShape Its = FCollisionShape::MakeSphere(Ball);
    if (World.OverlapBlockingTestByChannel(Eye, FQuat::Identity, ECC_Visibility, Its, Query))
    {
        if (!bFlow) return Blames(nullptr);
        --Rays;
        TArray<FOverlapResult> Found;
        World.OverlapMultiByChannel(Found, Eye, FQuat::Identity, ECC_Visibility, Its, Query);
        for (const FOverlapResult& Each : Found)
        {
            const APalmVehicle* const Car = Each.bBlockingHit ? Cast<APalmVehicle>(Each.GetActor()) : nullptr;
            if (Each.bBlockingHit && (!Car || Speed(*Car).SizeSquared2D() < 1.e4)) return Blames(Each.GetActor());
        }
    }
    FHitResult Hit;
    FCollisionQueryParams Beyond = Query;
    bool bFree = false;
    for (int32 Look = 0; Look < 4 && !bFree; ++Look)
    {
        if (Look) --Rays;
        const bool bHit = World.LineTraceSingleByChannel(Hit, Eye, Heart, ECC_Visibility, Beyond);
        const ACharacter* const Person = bHit ? Cast<ACharacter>(Hit.GetActor()) : nullptr;
        if (!bHit || (Person && !bPeople)) { bFree = true; break; }
        if (Person)
        {
            if (Person->GetVelocity().SizeSquared2D() < 2500. && Drawn(*Person, Eye, He)) return Blames(Person);
            Beyond.AddIgnoredActor(Person);
            continue;
        }
        const APalmVehicle* const Car = bFlow ? Cast<APalmVehicle>(Hit.GetActor()) : nullptr;
        if (!Car || Speed(*Car).SizeSquared2D() < 1.e4) return Blames(Hit.GetActor());
        Beyond.AddIgnoredActor(Car);
    }
    if (!bFree || !bFlow || Going.SizeSquared2D() < 1.e4) return bFree;
    --Rays;
    const FVector Back = Going * In;        // the same picture as it would be now, for those who go along with him
    if (!World.LineTraceSingleByChannel(Hit, Eye - Back, Heart - Back, ECC_Visibility, Query)) return true;
    if (const ACharacter* const Friend = bPeople ? Cast<ACharacter>(Hit.GetActor()) : nullptr)
        return FVector::DistSquared2D(Friend->GetVelocity(), Going) > FMath::Square(110.) || !Drawn(*Friend, Eye - Back, He - Back) || Blames(Friend);
    const APalmVehicle* const Beside = Cast<APalmVehicle>(Hit.GetActor());
    return !Beside || FVector::DistSquared2D(Speed(*Beside), Going) > FMath::Square(FMath::Max(250., Going.Size2D() * .4)) || Blames(Beside);
}

// A low wall or a hedge between them: the roof is still to be seen, and nothing of the wheels. A car that stands there is part of the street.
bool Sinks(const UWorld& World, const FCollisionQueryParams& Query, const FVector& Eye, const FVector& At, const FSubject& Him)
{
    FHitResult Hit;
    const FVector Sill = At + (Eye - At).GetSafeNormal2D() * Him.Half.Y - FVector(0., 0., Him.Drop - 34.);
    if (World.LineTraceSingleByChannel(Hit, Eye, Sill, ECC_Visibility, Query))
        return !Cast<APalmVehicle>(Hit.GetActor()) && !Cast<ACharacter>(Hit.GetActor()) && !(Hit.ImpactNormal.Z > .7 && Hit.ImpactPoint.Z < At.Z - Him.Drop + 60.);        // a street that rises a little is no wall
    return Him.Greens && Him.Greens->Hide(Eye, Sill) >= 1.f;
}

// So wide that he fills his part of the picture.
float Wide(double Away, bool bCar)
{
    return float(FMath::RadiansToDegrees(2. * FMath::Atan((bCar ? 780. : 330.) / FMath::Max(100., Away))));
}

// The gutter: the road as the traffic knows it ends some way before the kerb. No plants grow there and nobody has put a table there, and a parked car has a
// body that the rays find.
bool Gutter(const FVector& From, const FVector& Aside, double Nearest, double Farthest, FVector& Out)
{
    if (!PalmBeachTraffic::Active()) return false;
    for (double Off = Nearest; Off <= Farthest; Off += 40.)
    {
        const FVector P = From + Aside * Off;
        double Outside = 0.;
        if (PalmBeachTraffic::OnCarriageway(P.X, P.Y, &Outside) || Outside < 15. || Outside > 60.) continue;
        Out = P;
        return true;
    }
    return false;
}
}

bool PalmShots::Kerbside(const FVector& From, const FVector& Aside, double Nearest, double Farthest, FVector& Out) { return Gutter(From, Aside, Nearest, Farthest, Out); }

FVector PalmShots::FSubject::Soon(double In, double* OutYaw) const
{
    const double Pace = bCar && CVarCalm.GetValueOnGameThread() != 0 ? Turning : 0., Whole = FMath::Clamp(Pace * In, -80., 80.);      // no corner has more
    if (OutYaw) *OutYaw = Yaw;
    if (FMath::Abs(Whole) < 4.) return At + Going * In;
    if (OutYaw) *OutYaw = Yaw + Whole;
    const double Angle = FMath::DegreesToRadians(Whole), Bends = Whole / Pace;
    const FVector Right(-Going.Y, Going.X, 0.);
    return At + (Going * (FMath::Sin(Angle) / Angle) + Right * ((1. - FMath::Cos(Angle)) / Angle)) * Bends + Going.RotateAngleAxis(Whole, FVector::UpVector) * (In - Bends);
}

bool PalmShots::Allowed(EKind Kind) { return (Kind != EKind::Mount || CVarMount.GetValueOnGameThread() != 0) && (Kind != EKind::Wide || CVarWide.GetValueOnGameThread() != 0); }

bool PalmShots::FPlan::Worth() const { return Best > 1.8f || CVarCalm.GetValueOnGameThread() == 0; }

const TCHAR* PalmShots::Name(EKind Kind) { return Kind < EKind::Count ? Names[int32(Kind)] : TEXT("own"); }

PalmShots::EKind PalmShots::Named(const FString& Word)
{
    for (int32 I = 0; I < UE_ARRAY_COUNT(Names); ++I) if (Word == Names[I] && EKind(I) != EKind::Path) return EKind(I);
    return EKind::Count;
}

void PalmShots::Offer(FPlan& Plan, const FSubject& Him, const FBefore& Before, const TCHAR* Why, double Lead, EKind Only)
{
    Plan = FPlan();
    Plan.bBegun = true;
    Plan.Lead = Lead;
    const bool bCar = Him.bCar, bMoves = Him.Moves();
    const double Speed = Him.Going.Size2D(), Low = 35. - Him.Drop;
    const FVector Way = bMoves ? Him.Going.GetSafeNormal2D() : FRotator(0., Him.Yaw, 0.).Vector(), Right(-Way.Y, Way.X, 0.);
    const FVector Then = Him.At + Him.Going * Lead;
    const auto Is = [Why](const TCHAR* Word) { return Why && FCString::Strcmp(Why, Word) == 0; };
    const double Hand = FMath::RandBool() ? 1. : -1.;
    const bool bRig = PalmCarRig::Has(Him);

    const auto Wanted = [&](EKind Kind) { return Only == EKind::Count ? Kind != Before.Last : Kind == Only; };
    const auto Add = [&](EKind Kind, const FVector& From, const FVector& To, float FovFrom, float FovTo, float Blur, float InHand, float Seconds) -> FShot&
    {
        FShot& Shot = Plan.Tries.AddDefaulted_GetRef();
        Shot.Kind = Kind; Shot.From = From; Shot.To = To; Shot.FovFrom = FovFrom; Shot.FovTo = FovTo; Shot.Blur = Blur; Shot.Hand = InHand;
        Shot.Seconds = Him.bChased ? FMath::Min(Seconds, FMath::FRandRange(2.4f, 4.f)) : Seconds * FMath::FRandRange(.88f, 1.12f);
        return Shot;
    };
    // Two that stand at the side of the road, one on each side, and one far down it.
    const bool bSlow = bCar && bMoves && Speed < 1100. && CVarFlow.GetValueOnGameThread() != 0;       // in a queue: from nearer, so that he comes out from behind the one before him
    const auto Stand = [&](EKind Kind, double Ahead, double Aside, double Side, double Tall, float Narrowest, float Widest, float Blur, float InHand, float Seconds)
    {
        FVector P = Then + Way * Ahead;
        if (!Gutter(P, Right * Side, bCar ? 260. : 120., bCar ? 1700. : 1300., P)) P += Right * Side * Aside;
        P.Z = Him.At.Z - Him.Drop + Tall;
        FShot& Shot = Add(Kind, P, P, Narrowest, Widest, Blur, InHand, Seconds);
        Shot.bWorld = Shot.bFits = true;
    };

    if (bMoves && !Is(TEXT("turn")))        // while he turns nobody knows where he will be
    {
        if (Wanted(EKind::Kerb)) for (const double Side : {Hand, -Hand, Hand, -Hand})       // each time at another distance: a car may stand at the first
            Stand(EKind::Kerb, bCar ? FMath::Clamp(Speed * FMath::FRandRange(2., 3.), 1500., 4500.) : FMath::FRandRange(650., 1300.),
                bCar ? FMath::FRandRange(700., 1300.) : FMath::FRandRange(180., 420.), Side, FMath::FRandRange(45., 160.), 17.f, 58.f, .004f, .5f, 9.f);
        if (bSlow && Wanted(EKind::Kerb)) for (const double Side : {Hand, -Hand})           // over the roofs of the others
            Stand(EKind::Kerb, FMath::FRandRange(900., 1500.), FMath::FRandRange(600., 1000.), Side, FMath::FRandRange(210., 300.), 22.f, 58.f, .004f, .5f, 6.5f);
        if (Wanted(EKind::Tele) && !bRig)
            Stand(EKind::Tele, bCar ? FMath::FRandRange(5500., 8500.) : FMath::FRandRange(2200., 3500.), bCar ? 700. : 250., Hand, FMath::FRandRange(140., 240.), 9.f, 20.f, .008f, .35f, 5.f);
    }
    if (Wanted(EKind::Low) && bMoves && !bRig)
        bCar ? Add(EKind::Low, FVector(-420., 260. * Hand, Low), FVector(-40., 330. * Hand, Low + 10.), 62.f, 54.f, .003f, .6f, 4.5f)
             : Add(EKind::Low, FVector(-240., 90. * Hand, Low), FVector(-180., 60. * Hand, Low + 25.), 60.f, 54.f, .004f, .6f, 4.5f);
    if (Wanted(EKind::Nose) && !bRig)
        bCar ? Add(EKind::Nose, FVector(Him.Half.X + 620., 150. * Hand, 40.), FVector(Him.Half.X + 430., 60. * Hand, 55.), 44.f, 42.f, .005f, .3f, 4.5f)
             : Add(EKind::Nose, FVector(420., 50. * Hand, 45.), FVector(300., 40. * Hand, 50.), 42.f, 40.f, .006f, .3f, 4.5f);
    if (bRig)
    {
        const auto Rigs = [&](EKind Kind, PalmCarRig::EMove Move) { if (Wanted(Kind)) PalmCarRig::Offer(Plan, Move, Him, Before, Hand, Lead, Only != EKind::Count); };
        Rigs(EKind::Low, PalmCarRig::EMove::Low);
        Rigs(EKind::Side, PalmCarRig::EMove::Side);
        Rigs(EKind::Trail, PalmCarRig::EMove::Tail);
        Rigs(EKind::Nose, PalmCarRig::EMove::Front);
        if (!Is(TEXT("turn"))) Rigs(EKind::Tele, PalmCarRig::EMove::Pass);
    }
    if (Wanted(EKind::Mount) && bCar && Speed > 450. && CVarMount.GetValueOnGameThread() != 0)
    {
        // Screwed to the car, where nobody gets between: along its side to the road before it, or over the bonnet at him and at those who follow.
        const FVector H = Him.Half;
        FShot& Beside = Add(EKind::Mount, FVector(-H.X * .9, (H.Y + 82.) * Hand, Low + 25.), FVector(-H.X * .7, (H.Y + 92.) * Hand, Low + 38.), 70.f, 66.f, 0.f, .45f, 4.f);
        Beside.LookFrom = Beside.LookTo = FVector(H.X + 1400., H.Y * .2 * Hand, Low + 60.);
        FShot& Back = Add(EKind::Mount, FVector(H.X + 130., -(H.Y + 62.) * Hand, Low + 82.), FVector(H.X + 95., -(H.Y + 78.) * Hand, Low + 88.), 56.f, 52.f, 0.f, .4f, 4.f);
        Back.LookFrom = Back.LookTo = FVector(-H.X - 700., 0., Low + 62.);
    }
    const bool bSky = CVarWide.GetValueOnGameThread() != 0;
    if (Wanted(EKind::Wide) && bSky && !Him.bChased) for (const double End : {1., -1.})
    {
        // From before him and from behind him: he is in the lower third, the street runs away over him, and the sky has the rest.
        const double Big = bCar ? 1. : .5;
        Add(EKind::Wide, FVector(2700. * End, 380. * Hand, 720.) * Big, FVector(2050. * End, 260. * Hand, 560.) * Big, 72.f, 66.f, 0.f, .12f, 6.f).LookFrom = FVector(-2600. * End, 0., 230.) * Big;
        Plan.Tries.Last().LookTo = Plan.Tries.Last().LookFrom;
    }
    if (Wanted(EKind::Crane) && bCar && bSky)
    {
        // Up and back, and he drives into the street that opens before him: not down on the asphalt.
        FShot& Up = Add(EKind::Crane, FVector(-700., 200. * Hand, 120.), FVector(-2100., 420. * Hand, 800.), 58.f, 58.f, 0.f, .1f, 6.5f);
        Up.LookFrom = FVector(300., 0., 60.);
        Up.LookTo = FVector(900., 0., 200.);
    }
    else if (Wanted(EKind::Crane))
        bCar ? Add(EKind::Crane, FVector(-700., 200. * Hand, 120.), FVector(-1500., 420. * Hand, 1100.), 58.f, 50.f, 0.f, .1f, 6.5f)
             : Add(EKind::Crane, FVector(-350., 120. * Hand, 60.), FVector(-900., 300. * Hand, 800.), 58.f, 50.f, 0.f, .1f, 6.5f);
    if (Wanted(EKind::Crane) && bSlow)
        Add(EKind::Crane, FVector(-420., 330. * Hand, 230.), FVector(-900., 520. * Hand, 620.), 58.f, 50.f, 0.f, .1f, 6.f);
    if (Wanted(EKind::Shoulder) && !bCar)
        Add(EKind::Shoulder, FVector(-95., 48. * Hand, 62.), FVector(-110., 44. * Hand, 60.), 40.f, 38.f, .004f, .7f, 4.f).Ahead = 900.f;
    if (Wanted(EKind::Push) && bCar && !bMoves)
        Add(EKind::Push, FVector(900., 500. * Hand, 60.), FVector(560., 300. * Hand, 60.), 36.f, 30.f, .007f, .2f, 5.f);
    if (Wanted(EKind::Push) && !bCar)
    {
        // Up to his face: between the bars, so near, there is no room for his chest and his head.
        FShot& Near = Add(EKind::Push, FVector(520., 140. * Hand, 40.), FVector(230., 60. * Hand, 55.), 36.f, 30.f, .008f, .2f, 5.f);
        Near.LookFrom = FVector(0., 0., 45.);
        Near.LookTo = FVector(0., 0., 66.);
    }
    if (Wanted(EKind::Orbit) && Speed < (bCar ? 700. : 400.))
    {
        const double Begins = (bMoves ? 110. : 20.) * Hand;
        bCar ? Add(EKind::Orbit, FVector(820., Begins, 130.), FVector(820., Begins + 70. * Hand, 110.), 46.f, 46.f, .004f, .15f, 5.5f)
             : Add(EKind::Orbit, FVector(330., Begins, 40.), FVector(330., Begins + 80. * Hand, 45.), 46.f, 46.f, .005f, .15f, 5.5f);
    }
    // Twice there was no place: from high up, where hardly anything is in the way.
    const bool bHigh = Before.Misses >= 2 && Only == EKind::Count && CVarFlow.GetValueOnGameThread() != 0;
    if (bHigh) for (const double Side : {Hand, -Hand})
        bCar ? Add(EKind::Crane, FVector(-750., 250. * Side, 500.), FVector(-1050., 380. * Side, 820.), 56.f, 50.f, 0.f, .1f, 6.f)
             : Add(EKind::Crane, FVector(-450., 160. * Side, 420.), FVector(-700., 240. * Side, 650.), 56.f, 50.f, 0.f, .1f, 6.f);
    if (Wanted(EKind::Drone) && ((!Him.bChased && (Only == EKind::Drone || FMath::FRand() < .4f)) || bHigh))
        bCar ? Add(EKind::Drone, FVector(-3800., 500. * Hand, 2600.), FVector(-900., 200. * Hand, 420.), 60.f, 52.f, 0.f, .05f, 6.5f)
             : Add(EKind::Drone, FVector(-2600., 400. * Hand, 1900.), FVector(-500., 120. * Hand, 260.), 60.f, 52.f, 0.f, .05f, 6.5f);

    for (int32 I = Plan.Tries.Num() - 1; I > 0; --I) Plan.Tries.Swap(I, FMath::RandHelper(I + 1));
    Plan.bReady = Plan.Tries.IsEmpty();
    if (Is(TEXT("turn")) || Is(TEXT("stop")) || Is(TEXT("go")))
    {
        const EKind Fits = Is(TEXT("turn")) ? EKind::Crane : Is(TEXT("stop")) ? EKind::Push : EKind::Low;
        const int32 Its = Plan.Tries.IndexOfByPredicate([Fits](const FShot& S) { return S.Kind == Fits; });
        if (Its > 0) Plan.Tries.Swap(0, Its);       // the one that suits the moment is looked at first and has two points before the others
        Plan.Score = Its != INDEX_NONE ? 2.f : 0.f;
    }
}

bool PalmShots::Think(FPlan& Plan, const FSubject& Him, const FBefore& Before, int32 Rays)
{
    const AActor* const Who = Him.Who.Get();
    if (!Who) return Plan.bReady = true;
    const UWorld& World = *Who->GetWorld();
    const FCollisionQueryParams Alone = Without(Who);
    FCollisionQueryParams Both = Alone;     // for the pictures of two the other one is nothing that stands in the way
    const bool bStays = Plan.bCuts && (Him.bTalks || Him.bBoards || Him.bHides);        // where he goes now says nothing about where he will be
    if (const AActor* const With = Plan.bCuts ? Him.With.Get() : nullptr) Both.AddIgnoredActor(With);
    const auto Next = [&Plan] { ++Plan.At; Plan.Sample = Plan.Blocked = 0; Plan.Score = 0.f; };
    while (!Plan.bReady && Rays > 0)
    {
        if (Plan.At >= Plan.Tries.Num()) { Plan.bReady = true; break; }
        FShot& Shot = Plan.Tries[Plan.At];
        if (Plan.bCuts && Plan.Sample == 0 && Plan.Best > Shot.Prior + (Plan.bHurry ? 4.5f : CutsMost)) { Plan.bReady = true; break; }       // they go by their promise: none that is left can be better
        const FCollisionQueryParams& Query = Shot.Mix > 0.f ? Both : Alone;
        FHitResult Hit;
        double Yaw = Him.Yaw;
        const FVector Then = bStays ? Him.At : Him.Soon(Plan.Lead, &Yaw), Up = Him.Heart() - Him.At;
        if (Plan.Sample == 0)
        {
            ++Plan.Sample;
            if (Plan.bCuts && Him.Greens && FromAbove(Shot.Kind) && Leaves())
            {
                Rays -= 2;
                const float Veils = LeavesOf(Him, Shot, Plan.Lead);
                if (Veils > .24f)
                {
                    if (Plan.By.IsEmpty()) Plan.By = TEXT("crowns");
                    Next();
                    continue;
                }
                Plan.Score -= 14.f * Veils;
            }
            if (!Shot.bWorld) continue;
            // It stands on the ground there, and not on a roof or down some stairs.
            --Rays;
            const FVector P = Shot.From;
            const double Floor = Him.At.Z - Him.Drop;
            if (!World.LineTraceSingleByObjectType(Hit, FVector(P.X, P.Y, bStays ? P.Z : Floor + 400.), FVector(P.X, P.Y, Floor - 400.), FCollisionObjectQueryParams(ECC_WorldStatic), Query)
                || FMath::Abs(Hit.ImpactPoint.Z - Floor) > 200.) { Next(); continue; }
            Shot.From.Z = Shot.To.Z = P.Z - Floor + Hit.ImpactPoint.Z;
            continue;
        }
        if (Plan.Sample <= Samples)
        {
            const double Part = double(Plan.Sample - 1) / (Samples - 1);
            ++Plan.Sample;
            // How long until he is past a camera that stands; one that goes along is with him all the time.
            const FVector Way = Him.Going.GetSafeNormal2D();
            const double Speed = bStays ? 0. : Him.Going.Size2D();
            double Until = Shot.bWorld && Speed > 1. ? FMath::Clamp(FVector::DotProduct(Shot.From - Then, Way) / Speed, 0., double(Shot.Seconds)) : double(Shot.Seconds);
            if (Plan.bCuts) Until = FMath::Min(Until, 4.);                  // beyond that he goes another way, or not at all
            double Faces = Yaw;
            const FVector Base = bStays ? Him.At : Him.Soon(Plan.Lead + Until * Part, &Faces), Eye = Place(Shot, Base, Faces, Part);
            const FVector Sees = Shot.Mix > .75f || (Shot.Mix > .25f && Plan.Sample % 2) ? Him.Mate : Base + Up;     // of two of them both, one after the other
            const bool bOfRig = Shot.Car != PalmCarRig::EMove::None;        // what goes along with a car on an arm lets a mast and a parked car go by before it, and goes round the rest
            bool bSees = bOfRig && !Shot.bWorld ? PalmCarRig::Fits(Him, Shot, Base, Faces, Eye, Rays, Plan.By)
                : Clear(World, Query, Eye, Sees, Base, bOfRig ? 20.f : Shot.bWorld && !bStays ? 40.f : 25.f, bStays ? FVector::ZeroVector : Him.Going, Plan.Lead + Until * Part, Rays, Plan.By, Plan.bCuts);
            if (bSees && Shot.bWorld && Him.bCar && Plan.bCuts && CVarHidden.GetValueOnGameThread() > 0.f)
            {
                --Rays;
                if (Sinks(World, Query, Eye, Base, Him))
                {
                    bSees = false;
                    if (Plan.By.IsEmpty()) Plan.By = TEXT("lowwall");
                }
            }
            if (bSees)
            {
                if (!Plan.bCuts || !Him.Greens || (!Him.Greens->In(Eye, 35.) && Him.Greens->Hide(Eye, Sees) < 1.f)) continue;
                if (Plan.By.IsEmpty()) Plan.By = TEXT("leaves");
            }
            if (++Plan.Blocked > 1 || Plan.Sample == 2 || (Shot.Car == PalmCarRig::EMove::Side && Plan.Sample < 5)) Next();         // it must at least begin well
            continue;
        }
        float Veil = 0.f;
        if (Shot.Car == PalmCarRig::EMove::Pass)
        {
            Veil = PalmCarRig::Veiled(Him, Shot, Plan.Lead, Rays);
            if (Veil > .5f)
            {
                if (Plan.By.IsEmpty()) Plan.By = TEXT("people");
                Next();
                continue;
            }
        }
        --Rays;
        const FVector Base = Then + Up, Eye = Place(Shot, Then, Yaw, 0.);
        FVector Behind = (Base - Eye).GetSafeNormal();
        Behind.Z = FMath::Max(Behind.Z, .02);
        float Score = Plan.Score + 5.f - Plan.Blocked + FMath::FRandRange(0.f, 1.6f) + (Plan.bCuts ? 0.f : Shot.Likes) - 6.f * Veil;
        if (World.LineTraceSingleByChannel(Hit, Base, Base + Behind * 6000., ECC_Visibility, Query)) Score += 2.f;     // a street behind him, and not only sky
        if (Plan.bCuts)
        {
            Score += Shot.Prior;
            // Right before the lens there should be nothing: to the left, to the right and below.
            const bool bPast = Shot.Ahead > 0.f;                            // it looks past him into the street, and a wall there would be all there is
            const FVector Goal = Shot.Mix > 0.f ? FMath::Lerp(Base, Him.Mate, double(Shot.Mix)) : Base, Looks = bPast ? FRotator(0., Yaw, 0.).Vector() : (Goal - Eye).GetSafeNormal();
            const bool bAtCar = Shot.Car != PalmCarRig::EMove::None && !Shot.bWorld && Shot.Car != PalmCarRig::EMove::Side;       // there it is the car itself
            if (!bAtCar) for (const double Aside : {-20., 20., 0.})
            {
                --Rays;
                const FVector To = Aside != 0. ? Looks.RotateAngleAxis(Aside, FVector::UpVector) : (Looks - FVector(0., 0., .2)).GetSafeNormal();
                const FVector Out = Eye + To * (bPast ? 380. : FMath::Min(180., FVector::Dist(Eye, Goal) * .6));
                const bool bHit = World.LineTraceSingleByChannel(Hit, Eye, Out, ECC_Visibility, Query);
                const ACharacter* const Person = bHit ? Cast<ACharacter>(Hit.GetActor()) : nullptr;     // who walks is gone by then
                if ((bHit && (!Person || (Person->GetVelocity().SizeSquared2D() < 2500. && Drawn(*Person, Eye, Then)))) || (Him.Greens && Him.Greens->Touch(Eye, Out))) Score -= 1.8f;
            }
            if (CVarSay.GetValueOnGameThread() != 0) UE_LOG(LogPalmShots, Display, TEXT("PALM_SHOT tried %s score=%.1f blocked=%d m=%.1f prior=%.1f size=%d"), Name(Shot.Kind), Score, Plan.Blocked, FVector::Dist(Eye, Base) * .01, Shot.Prior, Shot.Size);
            if (Score > Plan.Best) { Plan.Spare = Plan.Chosen; Plan.SpareIs = Plan.Best; Plan.Best = Score; Plan.Chosen = Shot; }
            else if (Score > Plan.SpareIs) { Plan.Spare = Shot; Plan.SpareIs = Score; }
            Next();
            continue;
        }
        const FVector Way = Him.Going.GetSafeNormal2D(), From = (Eye - Base).GetSafeNormal2D();
        if (!Before.Way.IsZero() && FVector::DotProduct(From, Before.Way) > .866) Score -= 4.f;                         // nearly the same place looks like a mistake
        if (Shot.Kind == Before.Last || Shot.Kind == Before.Earlier) Score -= 3.f;
        const double Side = FVector::CrossProduct(Way, From).Z;
        if (Before.Side * Side < -.05 && (Shot.bWorld || Shot.Kind == EKind::Low)) Score -= 2.f;                       // he would go the other way at once
        if (Shot.Kind == EKind::Wide && Before.Last == EKind::Count && Shot.From.X < 0.) Score -= 3.f;                  // his own view was from behind, too
        if (Shot.Kind == EKind::Drone && CVarWide.GetValueOnGameThread() != 0) Score -= 4.f * PalmCity::Dark(Who);       // at night there is only a black street below
        if (!Him.Sun.IsZero()) Score += (Shot.Kind == EKind::Wide ? -1.5f : 2.2f) * float(FVector::DotProduct(From, Him.Sun.GetSafeNormal2D()));   // the side of him that has the light; the whole street looks best with the sun behind it
        if (Him.bChased && (Shot.Kind == EKind::Nose || (Shot.Kind == EKind::Mount && Shot.LookFrom.X < 0.))) Score += 3.f;        // they are behind him
        if (CVarSay.GetValueOnGameThread() != 0) UE_LOG(LogPalmShots, Display, TEXT("PALM_SHOT tried %s score=%.1f blocked=%d m=%.1f"), Name(Shot.Kind), Score, Plan.Blocked, FVector::Dist(Eye, Base) * .01);
        if (Score > Plan.Best) { Plan.Best = Score; Plan.Chosen = Shot; }
        Next();
    }
    if (Plan.At >= Plan.Tries.Num()) Plan.bReady = true;
    return Plan.bReady;
}

bool PalmShots::IsHeavy() { return CVarWeight.GetValueOnGameThread() != 0; }
bool PalmShots::Beats() { return CVarBeats.GetValueOnGameThread() != 0; }
bool PalmShots::Leaves() { return CVarLeaves.GetValueOnGameThread() != 0; }

void PalmShots::FRig::Begin(const FShot& Shot, const FSubject& Him)
{
    *this = FRig();
    Its = Shot;
    Yaw = Him.Yaw;
    High = Him.At.Z;
}

void PalmShots::FRig::Hands(const FSubject& Him)
{
    Yaw = Him.Yaw;
    High = Him.At.Z;
    Lead = FVector::ZeroVector;
    Gliding = 1.;
    Unseen = Tight = Sunk = 0.;
    Blocked = 0;
    Its.LookFrom = Its.LookTo = FVector::ZeroVector;
    if (Its.Car != PalmCarRig::EMove::None) { Say(TEXT("hands")); Its.Car = PalmCarRig::EMove::None; Its.FovFrom = Its.FovTo = Fov; }
    if (Its.bWorld) return;
    // It went along with him; from here on it stands and looks after him.
    Its.bWorld = true;
    Its.From = Its.To = Stood;
    Its.Ahead = 0.f;
    Its.FovFrom = Its.FovTo = Fov;
}

// Before it happens: in half a second something will be between them, and still a moment later, so it is no mast that goes by. Who drives away until then does not count.
bool PalmShots::FRig::Sees(const FSubject& Him, const UWorld& World, const FCollisionQueryParams& Query, const FVector& Up, double In) const
{
    double Then = Yaw;
    const FVector Next = Him.Soon(In, &Then), Base(Next.X, Next.Y, High + Next.Z - Him.At.Z);
    const FVector Eye = Place(Its, Base, Yaw + FMath::FindDeltaAngleDegrees(Him.Yaw, Then), (Clock + In - Its.Rest) / FMath::Max(.1f, Its.Seconds));
    FHitResult Hit;
    if (Him.Greens && (Him.Greens->In(Eye, 10.) || Him.Greens->Hide(Eye, Base + Up) >= 1.f)) return false;
    if (!World.LineTraceSingleByChannel(Hit, Eye, Base + Up, ECC_Visibility, Query) || Cast<ACharacter>(Hit.GetActor())) return true;
    const APalmVehicle* const Car = Cast<APalmVehicle>(Hit.GetActor());
    return Car && Speed(*Car).SizeSquared2D() > 1.e4;
}

const TCHAR* PalmShots::FRig::Tick(const FSubject& Him, float Step, FVector& OutAt, FRotator& OutWay, float& OutFov)
{
    const TCHAR* Over = Carry(Him, Step, OutAt, OutWay, OutFov);
    if (Him.Who.IsValid() && CVarWeight.GetValueOnGameThread() != 0) Knock(Him, Step, OutAt, OutWay, OutFov);
    // The place he has just left is no picture. Those of two, of the street before him or of a part of his car show more than him.
    if (Him.Who.IsValid() && Beats() && Its.Car == PalmCarRig::EMove::None && Its.Mix == 0.f && Its.Ahead == 0.f && Its.Kind != EKind::Path && Its.Kind != EKind::Mount && Its.Kind != EKind::Wide)
    {
        const FVector To = Him.Heart() - OutAt;
        const double Deep = To | OutWay.Vector(), Off = FMath::Abs(To | FRotationMatrix(OutWay).GetScaledAxis(EAxis::Y));
        Lost = Deep < 20. || Off > 1.04 * Deep * FMath::Tan(FMath::DegreesToRadians(double(OutFov) * .5)) ? Lost + Step : 0.;
        if (Lost > .12) Over = TEXT("left");
    }
    return Over;
}

// The same blow as the lens behind his car feels (PalmVehicleCamera), in the same frame and with the same beat. It is laid over the picture: what carries the camera knows nothing of it.
void PalmShots::FRig::Knock(const FSubject& Him, float Step, FVector& OutAt, FRotator& OutWay, float& OutFov)
{
    const FVector To = Him.Heart() - OutAt;
    const double Long = FMath::Max(50., To.Size());
    if (const APalmVehicle* const Car = Cast<APalmVehicle>(Him.Who.Get()))
    {
        const FPalmCarStance Now = FPalmCarStance::Of(*Car);
        if (Struck == INDEX_NONE) Struck = Car->GetWorld()->GetTimeSeconds() - Now.BlowAt < .15 ? Now.Blows - 1 : Now.Blows;       // a cut to the blow itself begins with it
        if (Struck != Now.Blows)
        {
            Blow.Hit(PalmDriveRig::Smooth(8.f, 50.f, Now.BlowKmh) * (Now.bBlowNose ? 1.f : .75f), Now.BlowSide);
            UE_LOG(LogPalmShots, Display, TEXT("PALM_SHOT blow kind=%s kmh=%.1f nose=%d side=%.1f hard=%.2f m=%.1f"), Name(Its.Kind), Now.BlowKmh, Now.bBlowNose ? 1 : 0, Now.BlowSide, Blow.Hard, Long * .01);
        }
        Struck = Now.Blows;
    }
    Blow.Move(Step);
    const float Near = Blow.Near(), Nods = Blow.Nods() * FMath::Clamp(float(900. / Long), .4f, 1.f);        // from far away it is less
    if (Near < .002f && Nods < .002f) return;
    const double Runs = Its.bWorld ? 0. : Near * FMath::Min(.22 * Long, 150.) * PalmDriveRig::Smooth(320.f, 620.f, float(Long));       // one that stands there, or is close to his flank, has its lens only
    OutAt += To / Long * Runs;
    OutFov *= 1.f - (Its.bWorld ? .17f : .11f) * Near;
    OutWay.Pitch -= 1.7f * Nods;
    OutWay.Roll += 1.9f * Nods * (FMath::Abs(Blow.Side) > .1f ? Blow.Side : 1.f);
    Away = FMath::Max(50., Away - Runs);
}

const TCHAR* PalmShots::FRig::Carry(const FSubject& Him, float Step, FVector& OutAt, FRotator& OutWay, float& OutFov)
{
    const AActor* const Who = Him.Who.Get();
    if (!Who) return TEXT("gone");
    if (Its.Car != PalmCarRig::EMove::None)
    {
        if (Frame++ > 0) Clock += Step;
        const TCHAR* Ends = Crane.Tick(Him, Its, Clock, OutAt, OutWay, OutFov);
        if (!Ends && (Clock >= Its.Seconds + Its.Rest + More || !PalmCarRig::IsOn())) Ends = TEXT("time");
        if (Crane.Covered()) Behind += Step;
        Stood = OutAt; Aim = OutWay; Fov = OutFov; Away = Crane.Sharp();
        return Ends;
    }
    const UWorld& World = *Who->GetWorld();
    const bool bFirst = Frame++ == 0;
    const TCHAR* Over = nullptr;            // the picture goes on all the same, until there is another
    if (!bFirst) Clock += Step;
    const double Part = (Clock - Its.Rest) / FMath::Max(.1f, Its.Seconds);

    // The bumps of the road and the jerks of the wheel do not reach the camera.
    const auto Follow = [Step](double Seconds) { return 1. - FMath::Exp(-Step / Seconds); };
    const bool bHeavy = Him.bCar && !Its.bWorld && Its.Kind != EKind::Mount && CVarWeight.GetValueOnGameThread() != 0;
    if (bHeavy)
    {
        if (bFirst) Turns.V = float(Him.Turning);           // a cut in a bend: it is under way already
        Turns.X = FMath::Clamp(float(FMath::FindDeltaAngleDegrees(Him.Yaw, Yaw)), -60.f, 60.f);
        Yaw = Him.Yaw + Turns.To(0.f, 4.6f, Step, .8f);
    }
    else if (!Him.bCar && !Its.bWorld && CVarWeight.GetValueOnGameThread() != 0)
    {
        // Who turns on his heel is not run round, or the whole street is swept through the picture: it stays on its side of him, and if he means it there is another picture.
        const double Off = FMath::FindDeltaAngleDegrees(Yaw, Him.Yaw), Pace = Its.Kind == EKind::Trail ? 100. : FMath::Lerp(50., 6., FMath::SmoothStep(35., 80., FMath::Abs(Off)));
        Yaw += FMath::Clamp(Off * Follow(.3), -Pace * Step, Pace * Step);
        AboutFace = FMath::Abs(Off) > 80. && Its.Kind != EKind::Trail ? AboutFace + Step : 0.;
        if (AboutFace > .9) Over = TEXT("passed");
    }
    else Yaw += FMath::FindDeltaAngleDegrees(Yaw, Him.Yaw) * Follow(Its.Kind == EKind::Mount ? .05 : .3);
    High += (Him.At.Z - High) * Follow(.18);
    if (FMath::Abs(Him.At.Z - High) > 200.) High = Him.At.Z;
    const FVector Base(Him.At.X, Him.At.Y, High), Heart = Base + (Him.Heart() - Him.At);
    FVector At = Place(Its, Base, Yaw, Part);
    FCollisionQueryParams Query = Without(Who);
    if (bHeavy)
    {
        // He leaps away from it, it runs up when he brakes, and in a bend it is carried outwards.
        const FVector Nose = FRotator(0., Him.Yaw, 0.).Vector(), Right(-Nose.Y, Nose.X, 0.);
        const float Pulls = float(FVector::DotProduct(Him.Push, Nose)) * .01f, Aside = float(FVector::DotProduct(Him.Push, Right)) * .01f;
        const float Most = .0025f * float(FVector::Dist2D(At, Heart));         // m: one that is close to him has less room for it
        const float Late = PalmDriveRig::Soft(Pulls * .26f, FMath::Min(Most, Pulls > 0.f ? 1.7f : 1.2f)), Out = PalmDriveRig::Soft(Aside * .16f, FMath::Min(Most, .9f));
        if (bFirst) { Hangs.Set(Late); Sways.Set(Out); }
        else { Hangs.To(Late, 2.6f, Step, .75f); Sways.To(Out, 2.8f, Step, .8f); }
        At -= Nose * (Hangs.X * 100.) + Right * (Sways.X * 100.);

        // Round what will be in the way, before it comes nearer. Whoever walks or drives there is gone in a moment, and so is a mast.
        const auto Free = [&](const FVector& From, const FVector& To)
        {
            FHitResult Met;
            if (!World.SweepSingleByChannel(Met, From, To, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(30.f), Query) || Met.bStartPenetrating) return 1.f;
            if (Cast<ACharacter>(Met.GetActor()) || Cast<APalmVehicle>(Met.GetActor())) return 1.f;
            const FVector Beside = FVector::CrossProduct(FVector::UpVector, (To - From).GetSafeNormal()).GetSafeNormal() * 75.;
            if (!World.LineTraceTestByChannel(From + Beside, To + Beside, ECC_Visibility, Query) && !World.LineTraceTestByChannel(From - Beside, To - Beside, ECC_Visibility, Query)) return 1.f;
            return Met.Time;
        };
        double Then = Him.Yaw;
        const FVector On = Him.Soon(.45, &Then) - Him.At;
        const double Swings = .6 * FMath::FindDeltaAngleDegrees(Him.Yaw, Then);
        const bool bCrowns = bCutting && Him.Greens && FromAbove(Its.Kind) && Its.Kind != EKind::Wide && Leaves();
        const auto Sides = [&](float Degrees)
        {
            const FVector Arm = (At - Heart).RotateAngleAxis(Degrees, FVector::UpVector), Later = Heart + FVector(On.X, On.Y, 0.), There = Later + Arm.RotateAngleAxis(Swings, FVector::UpVector);
            const float Opens = FMath::Min(Free(Heart, Heart + Arm), Free(Later, There));
            return bCrowns ? FMath::Min(Opens, 1.f - FMath::Clamp((LeavesAt(Him, There, Later, Fov) - .05f) * 2.f, 0.f, .8f)) : Opens;       // no ray finds a crown
        };
        if (!bFirst) Round.Move(Sides, Step, 1);
        At = Heart + (At - Heart).RotateAngleAxis(Round.Slide.X, FVector::UpVector);
        const FVector Later = Heart + FVector(On.X, On.Y, 0.);
        const float Lacks = 1.f - Free(Later, Later + (At - Heart).RotateAngleAxis(Swings, FVector::UpVector));
        if (bFirst) Short.Set(0.f);
        else Short.To(FMath::Min(Lacks, .55f), Lacks > Short.X ? 7.f : 2.4f, Step);
    }
    FHitResult Hit;
    if (bFirst) Fellow = Him.With;
    if (const AActor* const With = bCutting && Its.Mix > 0.f ? Fellow.Get() : nullptr)
    {
        if (Him.With == Fellow && !Him.Mate.IsZero()) FellowOff = Him.Mate - With->GetActorLocation();
        FellowAt = With->GetActorLocation() + FellowOff;
        Query.AddIgnoredActor(With);
    }
    const bool bTwo = bCutting && Its.Mix > 0.f && !FellowAt.IsZero();
    const double Least = bCutting ? double(CVarHidden.GetValueOnGameThread()) : 0.;
    const FVector Goal = bTwo ? FMath::Lerp(Heart, FellowAt, double(Its.Mix)) : Heart;

    if (!Its.bWorld)
    {
        // Never through a wall: at once nearer to him, and slowly back. Somebody who walks or drives by between them is no wall, but there may be one behind him.
        const double Long = FVector::Dist(Heart, At);
        FCollisionQueryParams Beyond = Query;
        double Free = Reach;                // a whole row of people: it stays where it is
        bool bSomebody = false;
        bPassing = false;
        for (int32 Look = 0; Look < 4; ++Look)
        {
            if (!World.SweepSingleByChannel(Hit, Heart, At, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(22.f), Beyond)) { Free = 1.; break; }
            const AActor* const Between = Hit.GetActor();
            const bool bCarBetween = !Hit.bStartPenetrating && Cast<APalmVehicle>(Between) && Hit.Distance < Long - 250.;
            if (!bCarBetween && !Cast<ACharacter>(Between) && Long > 1200. && !Hit.bStartPenetrating && CVarCalm.GetValueOnGameThread() != 0
                && !World.OverlapBlockingTestByChannel(At, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(35.f), Query)) { Free = 1.; bPassing = true; break; }      // a mast or a crown goes by
            if (!bCarBetween && !Cast<ACharacter>(Between)) { Free = Hit.bStartPenetrating ? 1. : FMath::Max(.12, double(Hit.Time)); break; }
            bPassing |= bCarBetween;
            bSomebody |= !bCarBetween;
            Beyond.AddIgnoredActor(Between);
        }
        if (bCutting && Its.Kind == EKind::Trail && Him.Greens) Free = FMath::Min(Free, FMath::Max(.3, Him.Greens->Free(Heart, At) - 35. / FMath::Max(1., Long)));      // out of the hedge he walks along
        if (Its.Kind == EKind::Mount && Free < .8) { Free = 1.; Over = TEXT("wall"); }          // nearer to him would be inside his own car
        Reach = Free < Reach ? Free : FMath::Min(Free, Reach + 300. * Step / FMath::Max(1., Long));
        if (bHeavy) Reach = FMath::Min(Reach, 1. - Short.X);
        if (bCutting && bFirst && Reach < .62 && Its.Kind != EKind::Trail) Over = TEXT("wall");    // no cut to a chin with a wall behind the lens
        Tight = Reach < .45 ? Tight + Step : 0.;
        At = Heart + (At - Heart) * Reach;
        if (bCutting && bSomebody && !bPassing && World.LineTraceSingleByChannel(Hit, At, Heart, ECC_Visibility, Query))        // who goes along between them all the time has his back in the picture
            if (const ACharacter* const Person = Cast<ACharacter>(Hit.GetActor())) bPassing = Drawn(*Person, At, Him.At);
        Unseen = bPassing ? Unseen + Step * (Least > 0. && Him.bBoards && !bSomebody ? Least / .6 : 1.) : 0.;       // the roof of the car he gets into is none of those
        if (Tight > .4 && Its.Kind != EKind::Trail) Over = TEXT("wall");                        // the one behind him is there for the places where nothing else has room
        if (Unseen > (Long > 1200. && CVarCalm.GetValueOnGameThread() != 0 ? (Least > 0. ? .6 : 1.) : Least > 0. ? Least : .6) && Its.Kind != EKind::Trail) Over = TEXT("hidden");
        if (Least > 0. && bFirst && bPassing && (bSomebody || !Him.bBoards) && Long < 1200. && Its.Kind != EKind::Trail) Over = TEXT("hidden");       // a back is no beginning
    }
    else
    {
        if (Its.Kind != EKind::Path && Frame % 3 == 1)
        {
            const bool bHit = World.LineTraceSingleByChannel(Hit, At, Goal, ECC_Visibility, Query);
            const ACharacter* const Person = bHit ? Cast<ACharacter>(Hit.GetActor()) : nullptr;
            const bool bPerson = Person != nullptr, bSolid = bHit && (!bPerson || (bCutting && Drawn(*Person, At, Him.At)));         // who walks by is soon gone, who stands there is not
            const bool bBlocked = bSolid || (bCutting && Him.Greens && Him.Greens->Hide(At, Goal) >= 1.f);
            bPassing = bSolid && (bPerson || Cast<APalmVehicle>(Hit.GetActor()));
            const bool bHisCar = Least > 0. && Him.bBoards && bPassing && !bPerson;
            Unseen = bBlocked ? Unseen + 3. * Step * (bHisCar ? Least / .8 : 1.) : 0.;
            if (Least > 0. && bFirst && bBlocked && !bHisCar) Over = TEXT("hidden");
        }
        if (Least > 0. && Him.bCar && Its.Kind != EKind::Path && Frame % 6 == 3) Sunk = Sinks(World, Query, At, Him.At, Him) ? Sunk + 6. * Step : 0.;
        if (Sunk > .7) Over = TEXT("hidden");
        if (Unseen > (!bPassing ? .35 : Him.bCar && Him.Going.Size2D() < 1100. && CVarFlow.GetValueOnGameThread() != 0 ? (Least > 0. ? .8 : 1.4) : Least > 0. ? Least : .8)) Over = TEXT("hidden");
        if (Its.Kind != EKind::Path && Him.Moves())
        {
            const double Past = FVector::DotProduct(Him.At - At, Him.Going.GetSafeNormal2D());
            if (Past > (Its.Kind == EKind::Tele ? 200. : Him.bCar ? 2200. : 600.)) Over = TEXT("passed");
        }
        if (Its.Kind != EKind::Path && FVector::DistSquared(Him.At, At) > FMath::Square(bCutting && !Its.bFits ? 3000. : 11000.)) Over = TEXT("far");
    }
    if (Unseen > 0. || bPassing) Behind += Step;
    if (bCutting && !bFirst && Its.Kind != EKind::Path)
    {
        if (Frame % 4 == 2 && Him.Moves() && !bTwo && Its.Kind != EKind::Mount && Its.Kind != EKind::Trail)
        {
            Blocked = Sees(Him, World, Query, Heart - Base, .45) || Sees(Him, World, Query, Heart - Base, .7) ? 0 : Blocked + 1;
            if (Blocked > 1 && !Over) Over = TEXT("ahead");
        }
        // One point of the picture a frame: is there something right before the lens?
        static constexpr double Across[] = {-.6, .6, 0., -.6, .6, 0., -.25, .25}, Upwards[] = {.55, .55, .6, -.55, -.55, -.6, 0., 0.};
        const int32 Point = Frame % 8;
        const double Broad = FMath::Tan(FMath::DegreesToRadians(Fov * .5));
        const FVector To = FRotator(Aim.Pitch, Aim.Yaw, 0.).RotateVector(FVector(1., Across[Point] * Broad, Upwards[Point] * Broad / 2.39)).GetSafeNormal();
        const FVector Out = At + To * (Its.Ahead > 0.f ? 260. : FMath::Min(170., Away * .6));
        const bool bHit = World.LineTraceSingleByChannel(Hit, At, Out, ECC_Visibility, Query);
        const ACharacter* const Person = bHit ? Cast<ACharacter>(Hit.GetActor()) : nullptr;
        const bool bClose = (bHit && (!Person || Drawn(*Person, At, Him.At))) || (Him.Greens && Him.Greens->Touch(At, Out));
        Close = bClose ? Close | (1u << Point) : Close & ~(1u << Point);
        const bool bCrowded = FMath::CountBits(uint32(Close)) >= 4;
        if (bCrowded) Before += Step;
        Crowd = bCrowded ? Crowd + Step : 0.;
        if (Crowd > .25 && !Over && Its.Kind != EKind::Trail) Over = TEXT("near");
        if (Frame % 8 == 5 && Him.Greens && FromAbove(Its.Kind)) Leafy = Leaves() && Him.Greens->Veil(At, Aim.Vector(), Broad, LeafFar) > .25f ? Leafy + 8. * Step : 0.;
        if (Leafy > .3 && !Over) Over = TEXT("near");
    }
    if (Clock >= Its.Seconds + Its.Rest + More && !Over) Over = TEXT("time");

    // The lens.
    Away = FMath::Max(50., FVector::Dist(At, Goal));
    const float Fits = Its.bFits ? FMath::Clamp(Wide(Away / Its.Fill, Him.bCar), Its.FovFrom, Its.FovTo) : float(FMath::Lerp(double(Its.FovFrom), double(Its.FovTo), Along(Its, Part)));
    Fov = bFirst || !Its.bFits ? Fits : float(Fov + (Fits - Fov) * Follow(Its.Kind == EKind::Tele ? 1.4 : .45));

    // Not at the middle of him: there is more room before him than behind. For one who comes straight at the camera it makes no difference.
    FVector To;
    if (Its.Kind == EKind::Path && !Its.bWatches)
    {
        To = FMath::Lerp(Its.LookFrom, Its.LookTo, Along(Its, Part));
        Away = FMath::Max(50., FVector::Dist(At, To));
    }
    else if (bTwo)
    {
        // Room before a face, on the side of the other one.
        const FVector Room = (Its.Mix > .5f ? Heart - FellowAt : FellowAt - Heart).GetSafeNormal2D();
        To = Goal + Room * FMath::Abs(Its.Mix - .5) * .36 * Away * FMath::Tan(FMath::DegreesToRadians(Fov * .5)) + FVector(0., 0., FMath::Lerp(Its.LookFrom.Z, Its.LookTo.Z, Along(Its, Part)));
    }
    else if (!Its.LookFrom.IsZero()) To = Base + Turned(Yaw, FMath::Lerp(Its.LookFrom, Its.LookTo, Along(Its, Part)));
    else if (Its.Ahead > 0.f) To = Heart + Turned(Yaw, FVector(Its.Ahead, 0., 0.));
    else
    {
        const FVector Room = Him.Moves() ? Him.Going.GetSafeNormal2D() * FMath::Min(Away * FMath::Tan(FMath::DegreesToRadians(Fov * .5f)) * .24, 420.) : FVector::ZeroVector;
        Lead = bFirst ? Room : Lead + (Room - Lead) * Follow(.5);
        To = Heart + Lead;
    }
    const FRotator Want = (To - At).Rotation();
    Aim = bFirst ? Want : Aim + (Want - Aim).GetNormalized() * (Its.bWorld ? Follow(.05 + .45 * Gliding) : 1.);
    Gliding = FMath::Max(0., Gliding - Step / 1.3);
    OutAt = Stood = At;
    OutWay = FRotator(Aim.Pitch, FRotator::NormalizeAxis(Aim.Yaw), 0.);
    OutFov = Fov;
    return Over;
}
