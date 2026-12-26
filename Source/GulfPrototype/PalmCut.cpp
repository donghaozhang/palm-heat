#include "PalmCut.h"
#include "PalmCityState.h"
#include "PalmMapBeachTraffic.h"
#include "PalmRoster.h"
#include "PalmVehicle.h"
#include "PalmVehicleCamera.h"
#include "Algo/StableSort.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "HAL/IConsoleManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogPalmCut, Log, All);

namespace PalmCut
{
using namespace PalmShots;

namespace Room              // inside, and not beside: where many files are compiled as one, others have an Aside of their own
{

TAutoConsoleVariable<int32> CVarEdit(TEXT("palm.Shots.Edit"), 1, TEXT("1 = the film is cut in scenes: from the whole place to his face and back, always from the same side of his way, short while they are after him and long while he walks, over the shoulder when two talk, away before something comes between, and his own view does not come in the middle of it. 0 = every picture is chosen by itself."));

TAutoConsoleVariable<int32> CVarDoor(TEXT("palm.Shots.Door"), 1, TEXT("1 = when the player gets into a car or out of it the film stands two and a half metres from that door, from his last steps until it is shut. 0 = it only does so while the game plays by itself, and from further off."));

TAutoConsoleVariable<float> CVarStuck(TEXT("palm.Shots.Stuck"), 2.f, TEXT("So many seconds a car stands until the film leaves what goes along behind it and beside it for a picture near by: a wheel, its face, the kerb. 0 = only when that picture is over."));

FVector Upwards(double Z) { return FVector(0., 0., Z); }
bool InLane(const FVector& P) { return PalmBeachTraffic::Active() && PalmBeachTraffic::OnCarriageway(P.X, P.Y); }
FVector Aside(const FVector& Way) { return FVector(-Way.Y, Way.X, 0.); }

// Where a camera of that picture is when it is so far through, with him there and turned like that.
FVector EyeOf(const FShot& Shot, const FVector& Base, double Yaw, double Part)
{
    const FVector P = FMath::Lerp(Shot.From, Shot.To, Part);
    if (Shot.bWorld) return P;
    if (Shot.Kind == EKind::Orbit) return Base + FRotator(0., Yaw + P.Y, 0.).Vector() * P.X + Upwards(P.Z);
    return Base + FRotator(0., Yaw, 0.).RotateVector(P);
}

// What it looks at when it is so far through.
FVector GoalOf(const FShot& Shot, const FSubject& Him, const FVector& Base, double Yaw, double Part)
{
    const FVector Heart = Base + Him.Heart() - Him.At, P = FMath::Lerp(Shot.LookFrom, Shot.LookTo, Part);
    if (Shot.Mix > 0.f) return FMath::Lerp(Heart, Him.Mate, double(Shot.Mix));
    if (Shot.Ahead > 0.f) return Heart + FRotator(0., Yaw, 0.).Vector() * Shot.Ahead;
    if (Shot.Kind == EKind::Path) return Shot.bWatches ? Heart : P;         // in the world
    return P.IsZero() ? Heart : Base + FRotator(0., Yaw, 0.).RotateVector(P);
}

double FovOf(const FShot& Shot, const FSubject& Him, double Away)
{
    const double Fits = FMath::RadiansToDegrees(2. * FMath::Atan((Him.bCar ? 780. : 330.) * Shot.Fill / FMath::Max(100., Away)));
    return Shot.bFits ? FMath::Clamp(Fits, double(Shot.FovFrom), double(Shot.FovTo)) : (Shot.FovFrom + Shot.FovTo) * .5;
}

// The picture when it is so far through, and what of the world is in it.
struct FSight
{
    FVector Eye, Looks, Right, Over;
    double Across;                          // half of what it shows from side to side, for every cm of the way

    FSight(const FShot& Shot, const FSubject& Him, const FVector& Base, double Yaw, double Part)
    {
        const FVector Goal = GoalOf(Shot, Him, Base, Yaw, Part);
        Eye = EyeOf(Shot, Base, Yaw, Part);
        Looks = (Goal - Eye).GetSafeNormal();
        Right = Aside(Looks.GetSafeNormal2D());
        Over = FVector::CrossProduct(Looks, Right);
        Across = FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(FovOf(Shot, Him, FVector::Dist(Eye, Goal)), 5., 120.)) * .5);
    }

    /** How far away that is; 0: it is not in the picture. */
    double Far(const FVector& What) const
    {
        const FVector To = What - Eye;
        const double Away = To | Looks;
        return Away < 150. || FMath::Abs(To | Right) > Away * Across || FMath::Abs(To | Over) > Away * Across / 2.39 ? 0. : Away;
    }
};

// What is to be in the picture round him, as a share of what the old ones showed: for the sizes 0 to 5.
constexpr float FillWalks[] = {.3f, .45f, .64f, 1.f, 2.f, 3.4f}, FillDrives[] = {.36f, .46f, .64f, 1.f, 1.9f, 3.f};

int32 BySize(double Part, const double (&Least)[5])
{
    for (int32 I = 0; I < 5; ++I) if (Part >= Least[I]) return I;
    return 5;
}

// The order in which a scene is told.
int32 Wanted(PalmCut::EScene Scene, const FBefore& Before, bool bRig)
{
    // With the cameras for cars: his face, a wheel, the street, his side, his tail. Far, middling, near and a part of it take turns, and no two of a size meet.
    static constexpr int32 Rolls[] = {2, 0, 4, 1, 3, 0, 4, 1};
    if (bRig && !Before.bReacts && (Scene == PalmCut::EScene::Drives || Scene == PalmCut::EScene::Chased)) return Rolls[Before.Place % UE_ARRAY_COUNT(Rolls)];
    static constexpr int32 Walks[] = {4, 2, 3, 1, 4, 2, 1, 3}, Stands[] = {2, 0, 3, 1, 4, 1}, Drives[] = {3, 1, 4, 0, 3, 2, 4, 1}, Chased[] = {3, 1, 4, 0, 2, 3, 1, 4}, Boards[] = {3, 2, 3, 1};
    if (Before.bReacts) return 1;
    const int32 Place = Before.Place == 0 && Before.Whole < 14. && Scene == PalmCut::EScene::Walks ? 1 : Before.Place;       // the place is known
    switch (Scene)
    {
    case PalmCut::EScene::Walks: return Walks[Place % UE_ARRAY_COUNT(Walks)];
    case PalmCut::EScene::Stands: return Stands[Place % UE_ARRAY_COUNT(Stands)];
    case PalmCut::EScene::Chased: return Chased[Place % UE_ARRAY_COUNT(Chased)];
    case PalmCut::EScene::Boards: return Boards[Place % UE_ARRAY_COUNT(Boards)];
    default: return Drives[Place % UE_ARRAY_COUNT(Drives)];
    }
}

struct FBook
{
    FPlan& Plan;
    const FSubject& Him;
    const FBefore& Before;

    FShot& Add(EKind Kind, const FVector& From, const FVector& To, float FovFrom, float FovTo, float Blur, float Hand, int32 Size = INDEX_NONE)
    {
        FShot& Shot = Plan.Tries.AddDefaulted_GetRef();
        Shot.Kind = Kind; Shot.From = From; Shot.To = To; Shot.FovFrom = FovFrom; Shot.FovTo = FovTo; Shot.Blur = Blur; Shot.Hand = Hand; Shot.Size = Size;
        return Shot;
    }

    /** One that stands in the world and turns after him. */
    void Stand(EKind Kind, const FVector& Then, const FVector& Way, double Ahead, double Off, double Side, double Tall, int32 Size, float Narrowest, float Blur, float Hand)
    {
        const bool bCar = Him.bCar;
        const FVector Right = Aside(Way);
        FVector P = Then + Way * Ahead;
        if (!Kerbside(P, Right * Side, bCar ? 260. : 120., bCar ? 1700. : 1300., P)) P += Right * Side * Off;
        P.Z = Him.At.Z - Him.Drop + Tall;
        FShot& Shot = Add(Kind, P, P, Narrowest, 62.f, Blur, Hand, Size);
        Shot.Fill = (bCar ? FillDrives : FillWalks)[Size];
        Shot.bWorld = Shot.bFits = true;
    }
};

// ---- two who talk

// The cameras stay on one side of the line between them. First both, then each over the other's shoulder, then their faces.
void Two(FBook& Book)
{
    const FSubject& Him = Book.Him;
    const FBefore& Before = Book.Before;
    const FVector He = Him.Heart(), Line = (Him.Mate - He).GetSafeNormal2D();
    if (Line.IsNearlyZero()) return;
    const double Between = FVector::Dist2D(He, Him.Mate), Head = Him.Mate.Z + 22., HisHead = Him.bCar ? He.Z + 15. : He.Z + 22.;
    float Other = 0.f;                      // what it costs to go over to the other side of them
    const auto Put = [&](EKind Kind, const FVector& From, const FVector& To, double Z, double RiseTo, float FovFrom, float FovTo, float Blur, float Mix, int32 Size) -> FShot&
    {
        FShot& Shot = Book.Add(Kind, FVector(From.X, From.Y, Z), FVector(To.X, To.Y, RiseTo), FovFrom, FovTo, Blur, .28f, Size);
        Shot.bWorld = true;
        Shot.Mix = Mix;
        Shot.Prior = -Other;
        return Shot;
    };
    const FVector Middle = (He + Him.Mate) * .5;
    // The first of them comes from the side on which the camera is already, if it is on one: whoever was on the left stays there.
    const bool bKnown = Before.Hand != 0. && Before.Misses == 0, bSided = Before.Hand != 0. || FMath::Abs(Before.Flow) > .25;
    const double First = Before.Hand != 0. ? Before.Hand : bSided ? FMath::Sign(Before.Flow) : FMath::RandBool() ? 1. : -1.;
    // Nobody is drawn who stands nearer to the lens than a metre and a third (APalmController::UpdateHiddenComponents), and without a shoulder it is no such picture.
    const double Back = Him.With.IsValid() ? FMath::Max(0., FVector::DotProduct(Him.With->GetActorLocation() - Him.Mate, Line)) : 0.;
    static const IConsoleVariable* const Hidden = IConsoleManager::Get().FindConsoleVariable(TEXT("palm.Shots.Hidden"));
    const bool bFaces = !Hidden || Hidden->GetFloat() > 0.f;        // his own back hides the other one as well as a stranger does
    for (const double Side : {First, -First})
    {
        if (bKnown && Side != First) break;
        Other = bSided && Side != First ? 3.f : 0.f;
        const FVector Out = Aside(Line) * Side;
        // Both of them: from straight beside the line and from two places further round, for where there is a wall.
        const double Half = Between * .5 + 125., Away = FMath::Max(430., Half * 2.05);
        const float Fov = float(FMath::RadiansToDegrees(2. * FMath::Atan(Half / Away)));
        for (const double Round : {0., 32., -32.})
        {
            const FVector Way = Out.RotateAngleAxis(Round, FVector::UpVector);
            Put(EKind::Both, Middle + Way * Away, Middle + Way * (Away - 70.) + Line * 25., He.Z - 12., He.Z - 6., Fov, Fov, .0035f, .5f, Between > 420. ? 3 : 2);
        }
        // Over his shoulder at the other one, and over that one's at him. Who sits in a car has no shoulder to look over.
        // The closer the two stand, the further out the lens has to be, or his back is all there is.
        const double Past = bFaces ? FMath::Clamp(31. * (Between + 105.) / FMath::Max(90., Between), 34., 62.) : 34., Tall = bFaces ? 6. : 4.;
        if (!Him.bCar) Put(EKind::Over, He - Line * 105. + Out * Past, He - Line * 98. + Out * (Past - 3.), Head + Tall, Head + Tall - 2., 34.f, 32.f, .006f, 1.f, 1);
        else Put(EKind::Over, He - Line * 60. + Out * 330., He - Line * 40. + Out * 310., Head + 8., Head + 4., 38.f, 35.f, .005f, 1.f, 1);
        Put(EKind::Over, Him.Mate + Line * (Back + 146.) + Out * 52., Him.Mate + Line * (Back + 138.) + Out * 48., HisHead + 6., HisHead + 4., Him.bCar ? 44.f : 34.f, Him.bCar ? 41.f : 32.f, .006f, .01f, 1);
        // Each by himself, a little off the line.
        const double Near = 215.;
        const FVector FromHim = (-Line * .82 + Out * .57) * Near, FromMate = (Line * .82 + Out * .57) * Near;
        Put(EKind::Alone, Him.Mate + FromHim, Him.Mate + FromHim * .9, Head + 3., Head + 1., 30.f, 28.f, .007f, 1.f, 0);
        if (!Him.bCar) Put(EKind::Alone, He + FromMate, He + FromMate * .9, HisHead + 3., HisHead + 1., 30.f, 28.f, .007f, .01f, 0);
    }
    // Their order; after that by the place there is for them.
    struct FTurn { EKind Kind; bool bMate; };
    static constexpr FTurn Order[] = {{EKind::Both, false}, {EKind::Over, true}, {EKind::Over, false}, {EKind::Alone, true}, {EKind::Alone, false}, {EKind::Both, false}, {EKind::Alone, true}, {EKind::Over, false}};
    const FTurn& Next = Order[Before.Place % UE_ARRAY_COUNT(Order)];
    for (FShot& Shot : Book.Plan.Tries)
    {
        const bool bMate = Shot.Mix > .75f, bBoth = Shot.Kind == EKind::Both;
        Shot.LookFrom = Shot.LookTo = Upwards(bBoth ? 6. : Him.bCar && !bMate ? 12. : Shot.Kind == EKind::Alone ? 23. : 18.);
        Shot.Seconds = PalmCut::Length(Shot.Size, FMath::Max(Him.Tense, .35f)) * FMath::FRandRange(.88f, 1.12f);
        Shot.Prior += (Shot.Kind == Next.Kind && (bBoth || bMate == Next.bMate) ? 5.f : Shot.Kind == Next.Kind ? 1.5f : 0.f) - (Shot.Kind == Before.Last ? 2.f : 0.f)
            - (Before.From.IsZero() ? 0.f : 3.f * float(FMath::Max(0., FVector::DotProduct((Shot.From - (bMate ? Him.Mate : He)).GetSafeNormal(), Before.From) - .9) * 10.));
    }
}

// ---- the door of a car

// Somebody drives through that place within the next seconds.
bool Driven(const APalmVehicle& But, const FVector& Eye)
{
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(But.GetWorld()))
    {
        const APalmVehicle* const Car = Each.Get();
        if (!Car || Car == &But || Car->IsHidden()) continue;
        const FVector To = Eye - Car->GetActorLocation(), Way = Car->GetActorForwardVector() * Car->GetSignedSpeed();
        if (To.SizeSquared2D() > FMath::Square(9000.) || FMath::Abs(To.Z) > 400.) continue;
        const double In = FMath::Clamp(FVector2D::DotProduct(FVector2D(To), FVector2D(Way)) / FMath::Max(1., Way.SizeSquared2D()), 0., 5.);
        if ((To - Way * In).SizeSquared2D() < FMath::Square(Car->GetHullExtentOld().Y + 70.)) return true;
    }
    return false;
}

// He is about to run into something. From beside that place: he comes in from one side of the picture and is stopped in the middle of it. The camera stands quite
// still, so it is he who moves, and the blow is the first thing that shakes it.
void Blow(FBook& Book, double Hand)
{
    const FSubject& Him = Book.Him;
    const APalmVehicle* const Car = Cast<APalmVehicle>(Him.Who.Get());
    const FVector Way = (Him.Meets - Him.At).GetSafeNormal2D(), Right = Aside(Way), Stops = Him.Meets - Way * Him.Half.X;       // the middle of his car, when its nose is there
    if (!Car || Way.IsNearlyZero()) return;
    const double Floor = Him.At.Z - Him.Drop;
    struct FStand { double Back, Off, Tall; float Fov; int32 Size; float Likes; };
    static constexpr FStand Stands[] = {{40., 800., 72., 60.f, 2, 1.6f}, {-60., 610., 58., 66.f, 2, 1.1f}, {330., 640., 84., 64.f, 2, .7f}, {90., 1150., 150., 48.f, 3, .6f}, {-30., 480., 52., 74.f, 2, .2f}};
    for (const double Side : {Hand, -Hand}) for (const FStand& Each : Stands)
    {
        const FVector P = Stops - Way * Each.Back + Right * Side * Each.Off, At(P.X, P.Y, Floor + Each.Tall);
        FShot& Shot = Book.Add(EKind::Path, At, At, Each.Fov, Each.Fov - 1.f, .002f, .3f, Each.Size);
        Shot.bWorld = true;
        Shot.LookFrom = Shot.LookTo = FVector(Stops.X, Stops.Y, Floor + 72.) - Way * (Each.Off * .2);         // more room on the side from which he comes
        Shot.Seconds = 2.5f;
        Shot.Prior = 4.f + Each.Likes + (Side == Hand ? 1.2f : 0.f) - (Driven(*Car, At) ? 3.f : 0.f);
    }
}

// It has come to a stand. Low before its bonnet and to one side, slowly nearer: what the blow has made of it, and him behind the glass. Where its nose is in a wall, from beside that.
void Wreck(FBook& Book, double Hand)
{
    const FSubject& Him = Book.Him;
    struct FStand { double Ahead, Out, Tall; float Fov, Likes; };
    static constexpr FStand Stands[] = {{205., 175., 100., 50.f, 1.8f}, {110., 265., 98., 50.f, 1.4f}, {10., 320., 104., 52.f, .8f}, {-90., 330., 116., 54.f, .2f}};
    for (const double Side : {Hand, -Hand}) for (const FStand& Each : Stands)
    {
        const auto At = [&](double Share) { return FVector(Him.Half.X + Each.Ahead * Share, (Him.Half.Y + Each.Out * Share) * Side, Each.Tall - Him.Drop); };
        FShot& Shot = Book.Add(EKind::Nose, At(1.), At(.66), Each.Fov, Each.Fov - 3.f, .003f, .35f, 1);
        Shot.LookFrom = Shot.LookTo = FVector(Him.Half.X * .42, 0., 88. - Him.Drop);
        Shot.Seconds = 2.1f;
        Shot.Prior = 5.f + Each.Likes + (Side == Hand ? .5f : 0.f);
    }
}

// He has got away from them into some corner: his face from before him, or from a quarter further round, and the lens stands in that place as still as he does. Many of them, for where he
// has gone there is a wall on one side of him at least.
void Hide(FBook& Book, double Hand)
{
    const FSubject& Him = Book.Him;
    const FVector Heart = Him.Heart();
    for (const double Round : {34., 52., 20., 72.}) for (const double Side : {Hand, -Hand}) for (const double Away : {285., 220.})
    {
        const FVector Eye = Him.At + FRotator(0., Him.Yaw + Round * Side, 0.).Vector() * Away + Upwards(Him.Head - 12.);
        const float Fov = float(FMath::RadiansToDegrees(2. * FMath::Atan(108. / Away)));
        FShot& Shot = Book.Add(EKind::Push, Eye, Eye, Fov, Fov, .006f, .1f, 1);
        Shot.LookFrom = Shot.LookTo = Upwards(Him.Head - 20.);
        Shot.bWorld = Shot.bStays = true;
        Shot.Seconds = 15.f;
        Shot.Prior = 9.f - .035f * float(FMath::Abs(Round - 36.)) - (Away < 250. ? .6f : 0.f) - (Side == Hand ? 0.f : .4f) + 1.5f * Lights(Shot, Him, Him.At, Him.Yaw)
            - (!Book.Before.From.IsZero() && FVector::DotProduct((Eye - Heart).GetSafeNormal(), Book.Before.From) > .866 ? 2.f : 0.f);
    }
}

// Two and a half metres from the door, where somebody would stand who holds it for him: before it, or behind it. The open leaf ends beside him in that picture and
// not before him. Further off from before the car and from behind it, along the side with the door, or over the bonnet from the other side. The camera stands there,
// he comes to it or gets out, and when he drives off it looks after him.
void Door(FBook& Book)
{
    const FSubject& Him = Book.Him;
    const APalmVehicle* const Car = Cast<APalmVehicle>(Him.bCar ? Him.Who.Get() : Him.With.Get());
    if (!Car) return;
    const FTransform Frame(FRotator(0., Car->GetActorRotation().Yaw, 0.), Car->GetActorLocation());
    const FVector Half = Car->GetHullExtentOld();
    const double Floor = Him.At.Z - Him.Drop;
    const bool bNear = AtDoors();
    double Flank = -1.;                     // where the wheel is, as a rule
    const FVector Leaf = DoorFor(*Car, Him, bNear ? &Flank : nullptr), Sill = Frame.InverseTransformPosition(Leaf);
    const double Skin = FMath::Abs(Sill.Y);
    // Past the bumper, a little further out than the door reaches: nearer to the lane than that somebody drives through the camera.
    struct FStand { double Ahead, Out, Tall, Slides; float Fov; int32 Size; float Likes; };
    const FStand Stands[] = {{Sill.X + 118., Skin + 212., 106., -28., 60.f, 2, 3.2f}, {Sill.X - 168., Skin + 200., 120., 28., 60.f, 2, 2.2f},
        {Half.X + 240., Half.Y + 135., 88., -45., 50.f, 2, .9f}, {-(Half.X + 270.), Half.Y + 145., 100., 45., 50.f, 2, .3f}, {Half.X + 640., Half.Y + 170., 150., -60., 36.f, 3, .8f},
        {-(Half.X + 690.), Half.Y + 170., 150., 60., 36.f, 3, .4f}, {Half.X * .5, -(Half.Y + 330.), 172., -40., 46.f, 2, .5f}, {-Half.X * .6, -(Half.Y + 520.), 165., 40., 42.f, 3, 0.f}};
    for (int32 I = bNear ? 0 : 2; I < UE_ARRAY_COUNT(Stands); ++I)
    {
        const FStand& Each = Stands[I];
        const FVector From = Frame.TransformPosition(FVector(Each.Ahead, Flank * Each.Out, 0.)), To = Frame.TransformPosition(FVector(Each.Ahead + Each.Slides, Flank * Each.Out, 0.));
        FShot& Shot = Book.Add(EKind::Door, FVector(From.X, From.Y, Floor + Each.Tall), FVector(To.X, To.Y, Floor + Each.Tall), Each.Fov, Each.Fov - 3.f, .003f, .4f, Each.Size);
        Shot.bWorld = true;
        // It keeps to his head all the way, so it sinks with him into the seat and comes up again with him.
        Shot.Mix = !bNear ? Him.bCar ? 0.f : .45f : Him.bCar ? .85f : .55f;
        if (Him.bCar && (!bNear || Him.Mate.IsZero())) { Shot.LookFrom = Shot.LookTo = FVector(-15., Flank * (Half.Y + 10.), 25.); Shot.Mix = 0.f; }        // at the door
        Shot.Seconds = FMath::Lerp(9.f, 4.5f, Him.Tense);
        const FVector Now = (Shot.From - Him.Heart()).GetSafeNormal();
        Shot.Prior = 3.f + Each.Likes + (Each.Size == Book.Plan.Wants ? 1.f : 0.f) - (Book.Before.Last == EKind::Door ? 2.5f : 0.f) - (FVector::DotProduct(Now, Book.Before.From) > .866 ? 4.f : 0.f);
        if (!bNear) { Shot.Prior -= InLane(Shot.From) ? 1.5f : 0.f; continue; }
        if (Driven(*Car, Shot.From)) Shot.Prior -= 6.f;
        if (Him.bCar) continue;
        // While he walks there he rather comes towards the lens than out of it, and never into it.
        const double Apart = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct((Leaf - Shot.From).GetSafeNormal2D(), (Him.Heart() - Shot.From).GetSafeNormal2D()), -1., 1.)));
        Shot.Prior -= 1.6f * float(FMath::SmoothStep(35., 90., Apart));
        const FVector Lens(Shot.From.X, Shot.From.Y, 0.);
        if (FMath::PointDistToSegment(Lens, FVector(Him.At.X, Him.At.Y, 0.), FVector(Leaf.X, Leaf.Y, 0.)) < 95.) Shot.Prior -= 4.f;
    }
}

// He gets out, and the picture that was on did not show it: from the side of that door, from far enough for the leaf and for all of him, and rather from beside him than along the car, where the
// leaf stands before his legs. Other cars may stand close by: along the gap between them, or over their roofs.
void Out(FBook& Book)
{
    const FSubject& Him = Book.Him;
    const APalmVehicle* const Car = Cast<APalmVehicle>(Him.Who.Get());
    if (!Car) return;
    const FTransform Frame(FRotator(0., Car->GetActorRotation().Yaw, 0.), Car->GetActorLocation());
    double Flank = -1.;
    const FVector Sill = Frame.InverseTransformPosition(DoorFor(*Car, Him, &Flank));
    const double Floor = Him.At.Z - Him.Drop, Steps = FMath::Abs(Sill.Y) + 45.;
    FVector Knees = Frame.TransformPosition(FVector(Sill.X - 5., Flank * Steps, 0.));
    Knees.Z = Floor + 42.;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmDirector), false, Car);
    Query.AddIgnoredActor(Car->GetDriverCharacter());
    // Degrees: 0 before the car, 90 straight out of the door, 180 behind the car.
    struct FRound { double Degrees, Away; float Likes; };
    static constexpr FRound Rounds[] = {{82., 350., 3.f}, {112., 350., 2.7f}, {58., 370., 2.5f}, {136., 380., 1.9f}, {38., 420., 1.7f}, {22., 470., 1.2f}, {155., 440., 1.1f}, {10., 520., .8f}, {168., 500., .6f}};
    for (const double Tall : {116., 196., 250.}) for (const FRound& Each : Rounds)
    {
        const double Round = FMath::DegreesToRadians(Each.Degrees);
        FVector Eye = Frame.TransformPosition(FVector(Sill.X - 5. + Each.Away * FMath::Cos(Round), Flank * (Steps + Each.Away * FMath::Sin(Round)), 0.));
        Eye.Z = Floor + Tall;
        FHitResult Hit;
        const bool bAll = Each.Degrees > 50. && !Car->GetWorld()->LineTraceSingleByChannel(Hit, Eye, Knees, ECC_Visibility, Query);
        const float Fov = float(FMath::RadiansToDegrees(2. * FMath::Atan(212. / FMath::Sqrt(FMath::Square(Each.Away) + FMath::Square(Tall - 100.)))));
        FShot& Shot = Book.Add(EKind::Door, Eye, Eye, Fov, Fov - 2.f, .003f, .4f, 2);
        Shot.bWorld = true;
        Shot.Mix = Him.Mate.IsZero() ? 0.f : .85f;
        Shot.LookFrom = Shot.LookTo = Him.Mate.IsZero() ? FVector(Sill.X, Flank * Steps, 30.) : Upwards(-32.);
        Shot.Seconds = 3.f;
        Shot.Prior = 5.f + Each.Likes + (bAll ? 2.2f : 0.f) - (Tall > 200. ? 1.6f : Tall > 120. ? .8f : 0.f) - (Driven(*Car, Eye) ? 6.f : 0.f);
    }
}
}
using namespace Room;

bool IsOn() { return CVarEdit.GetValueOnGameThread() != 0; }
bool AtDoors() { return CVarDoor.GetValueOnGameThread() != 0; }
FVector DoorFor(const APalmVehicle& Car, const FSubject& Him, double* OutFlank)
{
    const FTransform Frame(FRotator(0., Car.GetActorRotation().Yaw, 0.), Car.GetActorLocation());
    FVector Sill = Frame.InverseTransformPosition(Car.DriversDoor());
    const double Uses = FPalmCarStance::Of(Car).Door, Flank = Uses != 0. ? Uses : !Him.bCar ? (Frame.InverseTransformPosition(Him.At).Y > 0. ? 1. : -1.) : Sill.Y > 0. ? 1. : -1.;
    if (OutFlank) *OutFlank = Flank;
    Sill.Y = Flank * FMath::Abs(Sill.Y);
    return Frame.TransformPosition(Sill);
}
bool Stuck(const FSubject& Him, double StillFor) { return Him.bCar && CVarStuck.GetValueOnGameThread() > 0.f && StillFor > CVarStuck.GetValueOnGameThread(); }

const TCHAR* Name(EScene Scene)
{
    static const TCHAR* const Its[] = {TEXT("walks"), TEXT("stands"), TEXT("drives"), TEXT("chased"), TEXT("boards"), TEXT("talks")};
    return Scene < EScene::Count ? Its[int32(Scene)] : TEXT("-");
}

EScene SceneOf(const FSubject& Him, double StillFor)
{
    if (Him.bTalks && !Him.Mate.IsZero()) return EScene::Talks;
    if (Him.bBoards) return EScene::Boards;
    if (Him.bChased) return EScene::Chased;
    if (Him.bCar) return EScene::Drives;
    return StillFor > .5 ? EScene::Stands : EScene::Walks;
}

int32 SizeOf(const FSubject& Him, const FVector& Eye, const FVector& Heart, double Fov)
{
    const FVector To = Heart - Eye;
    const double Broad = FMath::Max(1., 2. * To.Size() * FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(Fov, 2., 150.)) * .5));
    if (!Him.bCar)
    {
        static constexpr double Least[] = {2.2, 1.25, .8, .42, .17};
        return BySize(180. * 2.39 / Broad, Least);          // a man's height in a picture as wide as in the cinema
    }
    static constexpr double Least[] = {.95, .56, .34, .19, .085};
    const FVector Nose = FRotator(0., Him.Yaw, 0.).Vector(), Way = To.GetSafeNormal2D();
    const double Across = FMath::Abs(FVector::CrossProduct(Way, Nose).Z), Along = FMath::Abs(FVector::DotProduct(Way, Nose));
    return BySize(2. * (Him.Half.X * Across + Him.Half.Y * Along) / Broad, Least);
}

int32 SizeOf(const FShot& Shot, const FSubject& Him)
{
    if (Shot.Size != INDEX_NONE) return Shot.Size;
    const FVector Eye = EyeOf(Shot, Him.At, Him.Yaw, .5), Heart = Him.Heart();
    return SizeOf(Him, Eye, Heart, FovOf(Shot, Him, FVector::Dist(Eye, Heart)));
}

double FlowOf(const FSubject& Him, const FVector& Eye, const FVector& Heart)
{
    const bool bTwo = Him.bTalks && !Him.Mate.IsZero();                     // of two it counts who is on the left
    const FVector Faces = bTwo ? (Him.Mate - Him.Heart()).GetSafeNormal2D() : Him.Faces();
    return FVector::DotProduct(Faces, Aside((Heart - Eye).GetSafeNormal2D())) * (bTwo || Him.Moves() ? 1. : .7);
}

double FlowOf(const FShot& Shot, const FSubject& Him) { return FlowOf(Him, EyeOf(Shot, Him.At, Him.Yaw, 0.), Him.Heart()); }

float Tension(const UWorld& World, const FSubject& Him, int32 Stars)
{
    static constexpr float ByStars[] = {0.f, .5f, .8f, .95f, 1.f, 1.f};
    float Out = ByStars[FMath::Clamp(Stars, 0, 5)];
    const double Quiet = PalmCity::QuietFor(&World), Speed = Him.Going.Size2D();
    if (Quiet < 10. && FVector::DistSquared2D(PalmCity::Now(&World).BangWhere, Him.At) < FMath::Square(7000.)) Out = FMath::Max(Out, .85f * float(1. - Quiet / 10.));
    Out += Him.bCar ? .4f * float(FMath::Clamp((Speed - 1300.) / 2400., 0., 1.)) : Speed > 560. ? .15f : 0.f;
    return FMath::Clamp(Out, 0.f, 1.f);
}

// The head of a lamp or the ground at its foot, and the near ones count more. He is to be seen himself where one is over him, and a car brings its own.
float Lights(const FShot& Shot, const FSubject& Him, const FVector& Then, double Yaw, double* OutDown)
{
    const FSight Sight(Shot, Him, Then, Yaw, .8);
    if (OutDown) *OutDown = -Sight.Looks.Z;
    if (!Him.Lamps) return 1.f;
    const double Floor = Him.At.Z - Him.Drop;
    double Seen = 0., Nearest = 1.e12;
    for (const FVector& Lamp : *Him.Lamps)
    {
        Nearest = FMath::Min(Nearest, FVector::DistSquared2D(Lamp, Then));
        for (const double Z : {Lamp.Z, Floor})
        {
            const double Far = Sight.Far(FVector(Lamp.X, Lamp.Y, Z));
            if (Far == 0.) continue;
            Seen += 1. / (1. + FMath::Square(Far / 5000.));
            break;
        }
    }
    const double On = Him.bCar ? .5 : 1. - FMath::Clamp((FMath::Sqrt(Nearest) - 600.) / 1400., 0., 1.);
    return float(FMath::Min(1., Seen * .5 + On * .5));
}

float Length(int32 Size, float Tense)
{
    static constexpr float Calm[] = {5.f, 5.4f, 6.2f, 7.f, 7.4f, 7.8f}, Quick[] = {1.6f, 1.8f, 2.1f, 2.5f, 2.9f, 3.f};
    const int32 I = FMath::Clamp(Size, 0, 5);
    return FMath::Lerp(Calm[I], Quick[I], FMath::Pow(FMath::Clamp(Tense, 0.f, 1.f), .7f));
}

FShot Trail(const FSubject& Him)
{
    FShot Shot;
    Shot.Kind = EKind::Trail;
    const double Hand = FMath::RandBool() ? 1. : -1.;
    if (Him.bCar)
    {
        Shot.From = FVector(-Him.Half.X - 640., 130. * Hand, 175.);
        Shot.To = FVector(-Him.Half.X - 560., 90. * Hand, 150.);
        Shot.LookFrom = Shot.LookTo = FVector(500., 0., 55.);
        Shot.FovFrom = 57.f;
        Shot.FovTo = 55.f;
    }
    else
    {
        Shot.From = FVector(-430., 85. * Hand, 62.);
        Shot.To = FVector(-385., 65. * Hand, 54.);
        Shot.LookFrom = Shot.LookTo = FVector(260., 0., 34.);
        Shot.FovFrom = 49.f;
        Shot.FovTo = 47.f;
        Shot.Blur = .003f;
    }
    Shot.Hand = .5f;
    Shot.Size = Him.bCar ? 3 : 2;
    Shot.Seconds = Length(Shot.Size, Him.Tense) * .8f;
    return Shot;
}

// Whoever is after him is in that picture, near enough to be more than a light, and no wall stands before him.
static bool Shown(const FSubject& Him, const FVector& Eye, float Tells)
{
    const AActor* const Who = Him.Who.Get();
    if (!Who || Him.Hunter.IsZero() || Tells < .4f || FVector::DistSquared2D(Him.Hunter, Him.At) > FMath::Square(4200.)) return false;
    FHitResult Hit;
    const FVector To = Him.Hunter + FVector(0., 0., 60.);
    return !Who->GetWorld()->LineTraceSingleByObjectType(Hit, Eye, To, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(SCENE_QUERY_STAT(PalmDirector), false, Who))
        || FVector::DistSquared(Hit.ImpactPoint, To) < FMath::Square(260.);
}

void Offer(FPlan& Plan, const FSubject& Him, const FBefore& Before, EScene Scene, const TCHAR* Why, double Lead, EKind Only)
{
    Plan = FPlan();
    Plan.bBegun = Plan.bCuts = true;
    Plan.Lead = Lead;
    const bool bNamed = Only != EKind::Count;
    if (bNamed && Only != EKind::Door && Scene == EScene::Boards && AtDoors()) Scene = Him.bCar ? EScene::Drives : EScene::Walks;       // it was asked for by name, whatever he does
    const float Dark = Him.Lamps ? FMath::SmoothStep(.25f, .65f, PalmCity::Dark(Him.Who.Get())) : 0.f;
    const bool bRig = PalmCarRig::Has(Him);
    int32 Wants = Wanted(Scene, Before, bRig);
    // On foot where no lamp burns there is only he: nearer to him.
    if (Dark > .5f && !Him.bCar && Wants > 2 && !Him.Lamps->ContainsByPredicate([&Him](const FVector& Lamp) { return FVector::DistSquared2D(Lamp, Him.At) < FMath::Square(3500.); })) Wants -= 2;
    Plan.Wants = Wants;
    FBook Book{Plan, Him, Before};
    if (Scene == EScene::Talks && !bNamed) Two(Book);
    else if (bNamed ? Only == EKind::Door : Scene == EScene::Boards) Door(Book);

    const bool bCar = Him.bCar, bMoves = Him.Moves(), bTurns = Why && FCString::Strcmp(Why, TEXT("turn")) == 0, bNight = PalmCity::Dark(Him.Who.Get()) > .5f;
    double ThenYaw = Him.Yaw;
    const FVector Then = Him.Soon(Lead, &ThenYaw), Up = Him.Heart() - Him.At;
    const FVector Way = Him.Faces().RotateAngleAxis(FMath::FindDeltaAngleDegrees(Him.Yaw, ThenYaw), FVector::UpVector);
    const double Speed = Him.Going.Size2D(), Low = 35. - Him.Drop;
    // On his right he goes to the right in the picture, and there the cameras stay for as long as he does not turn round or come straight at one of them.
    // A blow has stopped him and he sits there: whatever shows him is on his own side of the car.
    double HisSide = 0.;
    if (const APalmVehicle* const Wreck = Him.bWrecked && bCar && !bNamed && !bMoves && Scene != EScene::Boards && Beats() ? Cast<APalmVehicle>(Him.Who.Get()) : nullptr) DoorFor(*Wreck, Him, &HisSide);
    const bool bSits = HisSide != 0.;
    const double Hand = bSits ? HisSide : bNamed && Before.Wish != 0. ? Before.Wish : FMath::Abs(Before.Flow) > .25 ? FMath::Sign(Before.Flow) : FMath::RandBool() ? 1. : -1.;
    if (Why && FCString::Strcmp(Why, TEXT("crash")) == 0 && !bNamed)
    {
        if (!Him.Meets.IsZero()) Blow(Book, Hand);
        Algo::StableSortBy(Plan.Tries, [](const FShot& Shot) { return -Shot.Prior; });
        Plan.bReady = Plan.Tries.IsEmpty();
        return;
    }
    if (Why && FCString::Strcmp(Why, TEXT("wreck")) == 0 && !bNamed)
    {
        Plan.Tries.Reset();
        Wreck(Book, Hand);
        Algo::StableSortBy(Plan.Tries, [](const FShot& Shot) { return -Shot.Prior; });
        return;
    }
    if (Why && FCString::Strcmp(Why, TEXT("out")) == 0 && !bNamed && bCar)
    {
        Plan.Tries.Reset();
        Out(Book);
        Algo::StableSortBy(Plan.Tries, [](const FShot& Shot) { return -Shot.Prior; });
        return;
    }
    if (Why && FCString::Strcmp(Why, TEXT("hides")) == 0 && !bNamed)
    {
        Plan.Tries.Reset();
        Hide(Book, Hand);
        Algo::StableSortBy(Plan.Tries, [](const FShot& Shot) { return -Shot.Prior; });
        return;
    }
    const bool bSetsOff = Him.bSetsOff && !bNamed && Beats(), bOnFoot = Scene == EScene::Chased && !bCar && !bNamed && Beats(), bFlees = bOnFoot && Speed > 240.;
    if (bOnFoot) Plan.Wants = Wants = FMath::Min(Wants, Before.Runs == 0 ? 2 : 3);
    const auto May = [&](EKind Kind) { return Allowed(Kind) && (bNamed ? Kind == Only : Scene != EScene::Talks); };
    const auto Broad = [&](int32 I) { return FMath::Clamp(I, 1, bNight && !Him.Lamps ? 3 : 4); };

    if (bMoves && !bTurns && Scene != EScene::Boards)
    {
        const float Lasts = Length(Wants, Him.Tense);
        if (May(EKind::Kerb)) for (int32 I = 0; I < 4; ++I)
        {
            // He is by it when half of the picture is over. Low, or as high as an eye; a wide one from further off.
            const int32 Size = Broad(I < 2 ? Wants : Wants + (I == 2 ? 1 : -1));
            const double Ahead = Speed * Lasts * FMath::FRandRange(.45, .75), Off = Size > 3 ? 1.6 : 1.;
            Book.Stand(EKind::Kerb, Then, Way, bCar ? FMath::Clamp(Ahead, 1300., 5200.) : FMath::Clamp(Ahead, 520., 2700.), (bCar ? FMath::FRandRange(700., 1300.) : FMath::FRandRange(180., 420.)) * Off,
                I == 1 && Before.Flow == 0. ? -Hand : Hand, FMath::FRandRange(45., 160.), Size, 11.f, .004f, .5f);
        }
        if (May(EKind::Kerb) && bCar && Speed < 1100.) for (const double Side : {Hand, -Hand})      // over the roofs of a queue
            Book.Stand(EKind::Kerb, Then, Way, FMath::FRandRange(900., 1500.), FMath::FRandRange(600., 1000.), Side, FMath::FRandRange(210., 300.), Broad(Wants), 14.f, .004f, .5f);
        if (May(EKind::Tele) && !bRig)
            Book.Stand(EKind::Tele, Then, Way, bCar ? FMath::FRandRange(5000., 8000.) : FMath::FRandRange(2200., 3500.), bCar ? 700. : 250., Hand, FMath::FRandRange(140., 240.), FMath::Clamp(Wants, 1, 2), 6.f, .008f, .35f);
    }
    if (May(EKind::Kerb) && Scene != EScene::Boards && bCar && !bMoves) for (int32 I = 0; I < 3; ++I)
    {
        // In a queue he goes nowhere: from the pavement beside him, the wide ones over the roofs of the others, and one from behind at what he waits for.
        static constexpr double Away[] = {620., 800., 1050., 1500., 2300., 3000.};
        const int32 Size = Broad(I < 2 ? Wants : Wants > 2 ? Wants - 1 : Wants + 1);
        Book.Stand(EKind::Kerb, Then, Way, Away[Size] * FMath::FRandRange(.85, 1.15) * (I == 1 ? -1. : 1.), FMath::FRandRange(380., 800.), Hand, Size > 2 ? FMath::FRandRange(230., 310.) : FMath::FRandRange(70., 150.), Size, 11.f, .005f, .4f);
    }
    if (bRig && Scene != EScene::Boards)
    {
        const auto Rigs = [&](EKind Kind, PalmCarRig::EMove Move) { if (May(Kind)) PalmCarRig::Offer(Plan, Move, Him, Before, Hand, Lead, bNamed); };
        if (bMoves || bNamed || CVarStuck.GetValueOnGameThread() > 0.f) Rigs(EKind::Low, PalmCarRig::EMove::Low);
        if (bNamed || (bMoves && !bTurns)) Rigs(EKind::Side, PalmCarRig::EMove::Side);
        if (bMoves || bNamed) Rigs(EKind::Trail, PalmCarRig::EMove::Tail);
        Rigs(EKind::Nose, PalmCarRig::EMove::Front);
        if (!bTurns) Rigs(EKind::Tele, PalmCarRig::EMove::Pass);
    }
    if (May(EKind::Side) && Scene != EScene::Boards && (bMoves || !bCar) && !bRig)
    {
        // Beside him, as fast as he is. The one from further off looks over the roofs of the cars that are parked between.
        const double Slow = bMoves ? 1. : .5;
        if (bCar)
        {
            Book.Add(EKind::Side, FVector(-70., 640. * Hand, 25.), FVector(60., 610. * Hand, 35.), 47.f, 46.f, .003f, .45f);
            Book.Add(EKind::Side, FVector(-160., 1250. * Hand, 170.), FVector(120., 1230. * Hand, 150.), 46.f, 45.f, .002f, .3f);
        }
        else
        {
            Book.Add(EKind::Side, FVector(110. - 60. * Slow, 300. * Hand, 26.), FVector(110. - 60. * Slow + 40., 270. * Hand, 34.), 40.f, 38.f, .005f, .45f).LookFrom = FVector(30., 0., 38.);
            Plan.Tries.Last().LookTo = FVector(35., 0., 42.);
            Book.Add(EKind::Side, FVector(-30., 590. * Hand, 0.), FVector(50., 560. * Hand, 10.), 46.f, 45.f, .003f, .35f);
            Book.Add(EKind::Side, FVector(-90., 1150. * Hand, 70.), FVector(110., 1130. * Hand, 60.), 46.f, 46.f, .003f, .25f);
        }
    }
    if (May(EKind::Low) && bMoves && !bRig)
    {
        // By a wheel, but never straight beside the door: that is a dark wall and nothing else.
        if (bCar)
        {
            Book.Add(EKind::Low, FVector(-Him.Half.X - 330., (Him.Half.Y + 250.) * Hand, Low + 4.), FVector(-Him.Half.X - 190., (Him.Half.Y + 290.) * Hand, Low + 14.), 60.f, 56.f, .003f, .6f);
            Book.Add(EKind::Low, FVector(Him.Half.X + 210., (Him.Half.Y + 260.) * Hand, Low + 8.), FVector(Him.Half.X + 330., (Him.Half.Y + 230.) * Hand, Low + 16.), 58.f, 55.f, .003f, .6f);
        }
        else if (!bFlees) Book.Add(EKind::Low, FVector(-270., 120. * Hand, Low), FVector(-215., 95. * Hand, Low + 25.), 58.f, 54.f, .004f, .6f);
    }
    if (May(EKind::Nose) && Scene != EScene::Boards && !bRig)
    {
        if (bCar) Book.Add(EKind::Nose, FVector(Him.Half.X + 620., 170. * Hand, 40.), FVector(Him.Half.X + 430., 90. * Hand, 55.), 44.f, 42.f, .005f, .3f);
        else
        {
            Book.Add(EKind::Nose, FVector(420., 70. * Hand, 45.), FVector(320., 55. * Hand, 50.), 42.f, 40.f, .006f, .3f);
            Book.Add(EKind::Nose, FVector(690., 130. * Hand, 8.), FVector(560., 100. * Hand, 18.), 46.f, 44.f, .004f, .35f);
        }
    }
    // From before him and not far above the wet street, all of him, and what comes after him with its lamps on: once while he runs, and not at once. Without them it would be a black figure
    // before a black wall.
    if (bNamed ? Only == EKind::Low && !bCar && Speed > 240. && Beats() : bFlees && Before.Feet == 0 && Before.Runs > 0) for (const double Side : {Hand, -Hand})
    {
        if (Side != Hand && bNamed && Before.Wish != 0.) continue;
        FShot& Feet = Book.Add(EKind::Low, FVector(305., 165. * Side, Low + 4.), FVector(270., 148. * Side, Low + 6.), 56.f, 55.f, .004f, .6f, 2);
        Feet.LookFrom = Feet.LookTo = FVector(0., 0., Low + 48.);
        Feet.Likes = Side == Hand ? 3.5f : 2.2f;
    }
    if (bFlees)
    {
        // Where he will be in two seconds somebody waits for him, low, and he runs up to the lens and past it.
        for (const double Side : {Hand, -Hand})
        {
            Book.Stand(EKind::Kerb, Then, Way, Speed * FMath::FRandRange(2., 2.7), FMath::FRandRange(60., 130.), Side, FMath::FRandRange(60., 110.), 2, 11.f, .006f, .6f);
            Plan.Tries.Last().Likes = 1.6f;
        }
    }
    if (May(EKind::Mount) && bCar && Speed > 450.)
    {
        const FVector H = Him.Half;
        FShot& Beside = Book.Add(EKind::Mount, FVector(-H.X * .9, (H.Y + 82.) * Hand, Low + 25.), FVector(-H.X * .7, (H.Y + 92.) * Hand, Low + 38.), 70.f, 66.f, 0.f, .45f, 0);
        Beside.LookFrom = Beside.LookTo = FVector(H.X + 1400., H.Y * .2 * Hand, Low + 60.);
        FShot& Back = Book.Add(EKind::Mount, FVector(H.X + 130., (H.Y + 62.) * Hand, Low + 82.), FVector(H.X + 95., (H.Y + 78.) * Hand, Low + 88.), 56.f, 52.f, 0.f, .4f, 1);
        Back.LookFrom = Back.LookTo = FVector(-H.X - 700., 0., Low + 62.);
    }
    // Crowns stand along the pavement: on the other side of him, and over the middle of the road, there may be none.
    const bool bSides = PalmShots::Leaves() && (!bNamed || Before.Wish == 0.);
    if (May(EKind::Wide)) for (const double End : {1., -1.}) for (const double Side : {Hand, -Hand})
    {
        if (Side != Hand && !bSides) continue;
        const double Big = bCar ? 1. : .5;
        FShot& Shot = Book.Add(EKind::Wide, FVector(2700. * End, 520. * Side, 720.) * Big, FVector(2050. * End, 380. * Side, 560.) * Big, 70.f, 65.f, 0.f, .12f, 4);
        Shot.LookFrom = Shot.LookTo = FVector(-2600. * End, 0., 230.) * Big;
        Shot.Likes = Side == Hand ? 0.f : -.6f;
    }
    if (May(EKind::Crane)) for (const double Over : {1., -1., .25})
    {
        if (Over != 1. && !bSides) continue;
        const double Side = Hand * Over;
        const float Likes = Over == 1. ? 0.f : Over < 0. ? -.5f : -.8f;
        // With the black bars there is room for his wheels and for the end of the street only while the lens stays under the lamps.
        FShot& Shot = bCar ? Book.Add(EKind::Crane, FVector(bRig ? -760. : -700., 260. * Side, bRig ? 105. : 120.), FVector(-1900., (bRig ? 440. : 460.) * Side, bRig ? 500. : 720.), 57.f, 57.f, 0.f, .1f)
            : Book.Add(EKind::Crane, FVector(-380., 140. * Side, 60.), FVector(-880., 300. * Side, 620.), 56.f, 52.f, 0.f, .1f);
        Shot.LookFrom = bCar ? FVector(300., 0., bRig ? 0. : 60.) : FVector(120., 0., 30.);
        Shot.LookTo = bCar ? FVector(900., 0., bRig ? 110. : 200.) : FVector(420., 0., 60.);
        Shot.Likes = Likes;
        if (bCar && Speed < 1100. && bRig)
        {
            // From behind his bumper up and back, and the street opens before him: what burns over it and beside it is the picture, and not the asphalt round him.
            FShot& Opens = Book.Add(EKind::Crane, FVector(-560., 215. * Side, Low + 25.), FVector(-1250., 300. * Side, 250.), 62.f, 60.f, 0.f, .1f);
            Opens.LookFrom = FVector(420., 0., 62.);
            Opens.LookTo = FVector(1400., 0., 60.);
            Opens.Likes = Likes;
        }
        else if (bCar && Speed < 1100.) Book.Add(EKind::Crane, FVector(-420., 330. * Side, 230.), FVector(-900., 520. * Side, 620.), 58.f, 50.f, 0.f, .1f).Likes = Likes;
    }
    if (May(EKind::Shoulder) && !bCar && Scene != EScene::Boards)
        Book.Add(EKind::Shoulder, FVector(-125., 52. * Hand, 60.), FVector(-140., 47. * Hand, 57.), 42.f, 40.f, .004f, .7f, 1).Ahead = 900.f;
    if (May(EKind::Push) && (!bMoves || (bNamed && !bCar)))       // asked for by name it goes along with him
    {
        if (bCar) Book.Add(EKind::Push, FVector(900., 500. * Hand, 60.), FVector(560., 300. * Hand, 60.), 36.f, 30.f, .007f, .2f);
        else
        {
            FShot& Near = Book.Add(EKind::Push, FVector(470., 190. * Hand, 42.), FVector(250., 95. * Hand, 56.), 34.f, 30.f, .008f, .2f, 0);
            Near.LookFrom = Upwards(46.);
            Near.LookTo = Upwards(64.);
        }
    }
    if (May(EKind::Orbit) && Speed < (bCar ? 700. : bNamed ? 400. : 250.))
    {
        const double Begins = (bMoves ? 110. : 25.) * Hand;
        bCar ? Book.Add(EKind::Orbit, FVector(820., Begins, 130.), FVector(820., Begins + 60. * Hand, 110.), 46.f, 46.f, .004f, .15f)
             : Book.Add(EKind::Orbit, FVector(360., Begins, 36.), FVector(340., Begins + 60. * Hand, 42.), 44.f, 44.f, .005f, .15f);
    }
    if (May(EKind::Drone) && ((!bNight && Him.Tense < .3f && FMath::FRand() < .4f) || Before.Misses >= 2 || bNamed))
        bCar ? Book.Add(EKind::Drone, FVector(-3800., 700. * Hand, 2600.), FVector(-900., 260. * Hand, 420.), 60.f, 52.f, 0.f, .05f, 5)
             : Book.Add(EKind::Drone, FVector(-2600., 500. * Hand, 1900.), FVector(-560., 150. * Hand, 260.), 60.f, 52.f, 0.f, .05f, 5);
    if (Before.Misses >= 2 && !bNamed) for (const double Side : {Hand, -Hand})      // from high up, where hardly anything is in the way
        bCar ? Book.Add(EKind::Crane, FVector(-750., 250. * Side, 500.), FVector(-1050., 380. * Side, 820.), 56.f, 50.f, 0.f, .1f)
             : Book.Add(EKind::Crane, FVector(-450., 160. * Side, 420.), FVector(-700., 240. * Side, 650.), 56.f, 50.f, 0.f, .1f);
    if (May(EKind::Trail) && (!bRig || Scene == EScene::Boards || Before.Misses >= 2)) Plan.Tries.Add(Trail(Him));

    // What each of them would be after the last picture, before a single ray is spent.
    const FVector Heart = Then + Up;
    FSubject Soon = Him;                    // turned as he will be
    Soon.Yaw = ThenYaw;
    Soon.Going = Him.Going.RotateAngleAxis(FMath::FindDeltaAngleDegrees(Him.Yaw, ThenYaw), FVector::UpVector);
    for (FShot& Shot : Plan.Tries)
    {
        if (Shot.Mix > 0.f || Shot.Kind == EKind::Door) continue;           // they have it already
        const FVector Eye = EyeOf(Shot, Then, ThenYaw, 0.), Mid = EyeOf(Shot, Then, ThenYaw, .5);
        Shot.Size = SizeOf(Shot, Him);
        const bool bOfRig = Shot.Car != PalmCarRig::EMove::None;
        if (Shot.Kind != EKind::Trail && !bOfRig) Shot.Seconds = Length(Shot.Size, Him.Tense) * FMath::FRandRange(.88f, 1.12f);
        if (bRig && !bOfRig && bMoves) Shot.Seconds = FMath::Clamp(Shot.Seconds, 2.5f, 6.f);
        const int32 Off = Shot.Kind == EKind::Drone && Wants == 4 ? 0 : FMath::Abs(Shot.Size - Wants);      // from up there it is the place, too
        float Score = Off == 0 ? 3.f : Off == 1 ? .8f : -1.3f * (Off - 1);
        if (Before.Size != INDEX_NONE && Shot.Size == Before.Size) Score -= Shot.Size == Before.SizeBefore ? 7.f : 1.5f;       // three alike and nobody looks any more
        if (!Before.From.IsZero() && FVector::DotProduct((Eye - Heart).GetSafeNormal(), Before.From) > .866) Score -= FMath::Abs(Shot.Size - Before.Size) < 2 ? 7.f : 1.f;       // thirty degrees at least, or it looks like a mistake; straight nearer to him is another thing
        const double Flow = FlowOf(Soon, Eye, Heart);
        if (Before.Flow * Flow < -.06 && !bSits) Score -= 4.5f + (bCar && PalmShots::IsHeavy() ? 5.f * float(FMath::Min(1., -Before.Flow * Flow / .3)) : 0.f);       // he would go the other way at once
        if (Shot.Kind == Before.Last) Score -= 3.5f;
        else if (Shot.Kind == Before.Earlier) Score -= 1.5f;
        if (bOfRig) Score += Shot.Likes + FMath::Min(2.1f, .35f * (Before.Cuts - Before.UsedAt[int32(Shot.Kind)]));       // the one that has not been seen for longest
        else if (Shot.Kind == EKind::Trail) Score -= Him.bLooks ? -2.f : Him.Tense > .6f ? 2.f : 3.5f;      // his own view is much like it; but when he looks at something it shows him and that
        else if (bRig && Shot.Kind == EKind::Mount) Score -= 1.5f;         // the one by the wheel shows more of the same
        if (!bOfRig) Score += Shot.Likes;
        if (bCar && !bMoves && CVarStuck.GetValueOnGameThread() > 0.f) Score += Shot.Size <= 2 ? 1.2f : Shot.Size >= 4 ? -1.5f : 0.f;         // he stands: near by something still goes on
        if (Him.bLooks && (Shot.Kind == EKind::Wide && Shot.From.X < 0.)) Score += 1.5f;
        if (bNight) Score -= Shot.Kind == EKind::Drone ? 4.f : Him.Lamps ? 0.f : Shot.Size > 3 ? 1.5f : Shot.Kind == EKind::Tele ? 1.f : 0.f;      // a black street, and he a dot in it
        if (Dark > 0.f)                     // after dark a picture lives by what burns in it, and black grass from above is none
        {
            double Down = 0.;
            const float Lit = Lights(Shot, Him, Then, ThenYaw, &Down);
            Score -= Dark * (1.f - Lit) * (4.f + 12.f * float(FMath::Max(0., Down - .18)));
        }
        // Steep from above there is nothing behind a car but the road, however brightly it is lit: only when nothing else has room. The one that comes down from the sky shows the town first.
        if (bRig && !bOfRig && Shot.Kind != EKind::Drone && Before.Misses < 2) Score -= 14.f * float(FMath::Max(0., -FSight(Shot, Him, Then, ThenYaw, .8).Looks.Z - .24));
        if (!Him.Sun.IsZero()) Score += (Shot.Kind == EKind::Wide ? -1.5f : 2.f) * float(FVector::DotProduct((Eye - Heart).GetSafeNormal2D(), Him.Sun.GetSafeNormal2D()));
        if (Him.bChased && !Him.Hunter.IsZero())        // why he runs is to be seen: the nearest of them, too, and not as a dot. He keeps his distance until then
        {
            const FSight Sight(Shot, Him, Then, ThenYaw, .5);
            const double Far = Sight.Far(Him.Hunter + Then - Him.At);
            Shot.Tells = Far > 0. ? float(FMath::Min(1., 440. / (2. * Far * Sight.Across) / .11)) : 0.f;
            Score += (bCar ? 3.f : 2.5f) * Shot.Tells;
        }
        else if (Him.bChased && (Shot.Kind == EKind::Nose || (Shot.Kind == EKind::Mount && Shot.LookFrom.X < 0.) || (Shot.Kind == EKind::Wide && Shot.From.X > 0.))) Score += bCar ? 2.f : 1.f;       // they are somewhere behind him
        if (Shot.Kind == EKind::Wide && bCar && !bMoves) Score -= 1.5f;         // one roof among many: nobody finds him
        if (Mid.Z < Him.At.Z - Him.Drop + 260. && Shot.Kind != EKind::Mount && Shot.Kind != EKind::Trail && (!bOfRig || Shot.bWorld) && InLane(Mid)) Score -= bCar && !Shot.bWorld ? .8f : 2.5f;        // where the others drive somebody comes through the picture, or through the camera
        if (bTurns && Shot.Kind == EKind::Crane) Score += 2.f;
        if (bTurns && bOfRig) Score += Shot.Car == PalmCarRig::EMove::Tail ? 1.8f : 1.f;       // they go into the bend before him
        if (Scene == EScene::Boards) Score -= 3.f;
        // A car that sets off is a wheel that begins to throw water, or a pair of lamps: nothing from above, and nothing from far away.
        if (bSetsOff) Score += Shot.Kind == EKind::Low ? (Shot.From.X < 0. ? 7.5f : 6.f) : Shot.Kind == EKind::Nose ? 5.5f : -7.f;
        if (bSits)
        {
            // From a wheel nobody sees him, and the next moment he will open that door.
            const double Beside = FRotator(0., ThenYaw, 0.).UnrotateVector(Eye - Then).Y * HisSide;
            Score += Shot.Kind == EKind::Low || Shot.Kind == EKind::Mount ? -14.f : Shot.Kind == EKind::Nose || Shot.Kind == EKind::Push ? 1.5f : Shot.Kind == EKind::Crane || Shot.Kind == EKind::Wide ? -2.f : 0.f;
            Score += Beside > 60. ? 2.5f : Beside < -60. ? -2.5f : 0.f;
        }
        if (bOnFoot)
        {
            // As high as his shoulder, and he a third of the picture at least: from the roofs he who runs for his life is a dot at the lower edge.
            const double Floor = Then.Z - Him.Drop, Tall = 180. / FMath::Max(1., 2. * FVector::Dist(Eye, Heart) * FSight(Shot, Him, Then, ThenYaw, 0.).Across * .5625);
            if (Before.Misses < 2 && FMath::Max3(Eye.Z, Mid.Z, Shot.bWorld ? Eye.Z : Then.Z + Shot.To.Z) > Floor + 260.) Score -= 10.f;
            if (Tall < .36) Score -= 7.f * float(1. - Tall / .36);
            if (Before.Runs == 0) Score += Shot.Kind == EKind::Nose || Shot.Kind == EKind::Side ? 3.f : Shot.Kind == EKind::Kerb ? 0.f : -1.5f;        // how he sets off
            else if (Shot.Kind == EKind::Nose || Shot.Kind == EKind::Side) Score += 1.2f;
            if (Shot.Kind == EKind::Low && (Before.Feet > 0 || !Shown(Him, Eye, Shot.Tells))) Score -= 12.f;
        }
        if (bFlees)
        {
            const bool bBack = FVector::DotProduct((Eye - Heart).GetSafeNormal2D(), Way) < -.3;
            Score += bBack ? (Before.Backs > 0 ? -7.f : -1.5f) : Before.Backs > 0 ? 2.f : 0.f;
            if (Shot.Size > 3) Score -= 2.f;
            if (Shot.Kind == EKind::Shoulder) Score -= 4.f;         // at a run, and round a corner, it is a wall with half of him before it
            Shot.Seconds = FMath::Clamp(Shot.Seconds, 2.1f, 3.f);
        }
        Shot.Prior = Score;
    }
    Algo::StableSortBy(Plan.Tries, [](const FShot& Shot) { return -Shot.Prior; });
    Plan.bReady = Plan.Tries.IsEmpty();
}

// ---- the numbers

void FTally::Cut(bool bCrossed, bool bAlike, bool bJump, const TCHAR* Why)
{
    ++Shots;
    Crossed += bCrossed;
    Alike += bAlike;
    Jumps += bJump;
    Reasons += Why && FCString::Strcmp(Why, TEXT("time")) != 0 && FCString::Strcmp(Why, TEXT("own")) != 0;
}

void FTally::Say(const TCHAR* When)
{
    if (Shots > 0) UE_LOG(LogPalmCut, Display, TEXT("PALM_CUT tally edit=%d when=%s film_s=%.1f own_s=%.1f shots=%d mean_s=%.1f crossed=%d alike=%d jumps=%d hidden_s=%.1f near_s=%.1f black_s=%.1f reasons=%d"), IsOn() ? 1 : 0, When, Film, Own, Shots,
        Film / FMath::Max(1, Shots), Crossed, Alike, Jumps, Hidden, Crowded, Black, Reasons);
    *this = FTally();
}
}
