#include "PalmDirector.h"
#include "GulfCharacter.h"
#include "PalmAuto.h"
#include "PalmCityState.h"
#include "PalmController.h"
#include "PalmLens.h"
#include "PalmMap.h"
#include "PalmMapBeachLook.h"
#include "PalmPed.h"
#include "PalmRoster.h"
#include "PalmTwin.h"
#include "PalmVehicle.h"
#include "PalmVehicleCamera.h"
#include "PalmWeaponWheel.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "ContentStreaming.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/LocalLightComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

DEFINE_LOG_CATEGORY_STATIC(LogPalmDirector, Log, All);

using namespace PalmShots;

namespace
{
TAutoConsoleVariable<int32> CVarShots(TEXT("palm.Shots"), 1, TEXT("1 = while he plays by himself a director chooses the pictures: eleven ways to film him, each tried out before the cut. 0 = the four simple ones."));

TAutoConsoleVariable<int32> CVarMoments(TEXT("palm.Shots.Moments"), 1, TEXT("A blast, a crash at speed, a house that comes down and his own fall get a picture of their own, and slow time: 1 = while he plays by himself, 2 = while the player plays, too, 0 = never."));
TAutoConsoleVariable<int32> CVarKey(TEXT("palm.Shots.Key"), 1, TEXT("1 = who drives can ask for the film camera and drive on (palm.Shots.Drive, or its key). 0 = he cannot."));
TAutoConsoleVariable<int32> CVarSun(TEXT("palm.Shots.Sun"), 1, TEXT("1 = by day the film camera would rather see the side of him that has the sun, and there is a little more light where he is in the shade. 0 = it does not mind."));

TAutoConsoleVariable<int32> CVarIdle(TEXT("palm.Shots.Idle"), 1, TEXT("1 = when the player touches nothing for a while and all is quiet, the film camera shows him and his street until he does. 2 = in a scripted run, too. 0 = never."));
TAutoConsoleVariable<float> CVarIdleAfter(TEXT("palm.Shots.IdleAfter"), 50.f, TEXT("So many seconds without a key, a button or the mouse, before the film camera begins (palm.Shots.Idle)."));

TAutoConsoleVariable<int32> CVarAhead(TEXT("palm.Shots.Ahead"), 1, TEXT("1 = the film sees a crash coming half a second before it happens and stands beside that place by then. 0 = it comes when it has happened."));

constexpr double Early = 1.2;           // so long before a cut it begins to think about the next picture
constexpr int32 Rays = 6, UrgentRays = 14;
constexpr double EditEarly = 1.6;       // with palm.Shots.Edit, which has more places to look at
constexpr int32 EditRays = 8, EditUrgent = 22;

bool IsWhy(const TCHAR* Word, const TCHAR* Which) { return Word && FCString::Strcmp(Word, Which) == 0; }
bool IsPatrol(const APalmVehicle& Car) { return Car.GetDisplayName().Contains(TEXT("Police")) || Car.GetDisplayName().Contains(TEXT("SWAT")); }
/** The picture that runs is no good any more. */
bool Spoilt(const TCHAR* Why)
{
    for (const TCHAR* const Each : {TEXT("gone"), TEXT("wall"), TEXT("hidden"), TEXT("ahead"), TEXT("near"), TEXT("passed"), TEXT("far"), TEXT("left"), TEXT("swallowed")}) if (IsWhy(Why, Each)) return true;
    return false;
}

// ---- the great moments

// How slowly the time goes, for how many real seconds; how long the picture is.
struct FPace { const TCHAR* Name; float Rate, Slow, Seconds; };
FPace PaceOf(EPalmEvent Kind)
{
    switch (Kind)
    {
    case EPalmEvent::Crash: return {TEXT("crash"), .35f, 1.3f, 3.f};
    case EPalmEvent::Collapse: return {TEXT("collapse"), .45f, 2.5f, 5.5f};
    case EPalmEvent::Down: return {TEXT("down"), .4f, 1.8f, 3.4f};
    default: return {TEXT("blast"), .3f, 1.8f, 3.8f};
    }
}

// The places for the camera, the best first, each of them on both sides. False: there are no more.
bool StandFor(EPalmEvent Kind, int32 Try, double Hand, const FVector& Where, const FSubject& Him, FShot& Shot)
{
    const auto Up = [](double Z) { return FVector(0., 0., Z); };
    const int32 Step = Try / 2;
    const double Side = Try % 2 ? -Hand : Hand, Floor = Him.At.Z - Him.Drop;
    const FVector He(Him.At.X, Him.At.Y, Floor);
    FVector Way = (Where - He).GetSafeNormal2D();
    if (Way.IsNearlyZero()) Way = FRotator(0., Him.Yaw, 0.).Vector();
    const FVector Right(-Way.Y, Way.X, 0.);
    Shot = FShot();
    Shot.Kind = EKind::Path;
    Shot.bWorld = true;
    Shot.Seconds = PaceOf(Kind).Seconds;
    if (Kind == EPalmEvent::Blast)
    {
        // He stands before the fire. Never nearer to it than twenty-four metres, or its smoke is all there is to see.
        if (Step > 3) return false;
        const double Far = FVector::Dist2D(Where, He), Back = FMath::Max(700., 2400. - Far), Wide = FMath::Max(2400., Far * .8 + 1300.);
        Shot.From = Step == 0 ? He - Way * Back + Right * Side * 300. + Up(80.) : Step == 1 ? FMath::Lerp(He, FVector(Where.X, Where.Y, Floor), .5) + Right * Side * Wide + Up(170.)
            : Step == 2 ? He - Way * (Back + 500.) + Right * Side * 900. + Up(850.) : He - Way * (Back + 1200.) + Right * Side * 400. + Up(1700.);
        Shot.To = Shot.From + (Step == 1 ? Right * Side : -Way) * 260. + Up(45.);
        Shot.LookFrom = FMath::Lerp(He + Up(170.), Where + Up(90.), .7);
        Shot.LookTo = FMath::Lerp(He + Up(170.), Where + Up(380.), .85);
        Shot.FovFrom = Step == 1 ? 56.f : 50.f;
        Shot.FovTo = Shot.FovFrom - 4.f;
        Shot.Hand = .5f;
        return true;
    }
    if (Kind == EPalmEvent::Collapse)
    {
        if (Step > 3) return false;
        static constexpr double Angles[] = {30., 65., 100., 45.}, Away[] = {5200., 5600., 6000., 7000.}, High[] = {170., 170., 170., 1700.};
        const FVector Out = (-Way).RotateAngleAxis(Angles[Step] * Side, FVector::UpVector);
        Shot.From = FVector(Where.X, Where.Y, Floor) + Out * Away[Step] + Up(High[Step]);
        Shot.To = Shot.From + Out * 600. + Up(90.);
        Shot.LookFrom = Where - Up(100.);
        Shot.LookTo = FVector(Where.X, Where.Y, FMath::Lerp(Floor, Where.Z, .5));
        Shot.FovFrom = 62.f;
        Shot.FovTo = 57.f;
        Shot.Hand = .45f;
        return true;
    }
    if (Kind == EPalmEvent::Crash)
    {
        if (Step > 2) return false;
        static constexpr double Begins[] = {50., 135., 60.}, Ends[] = {82., 105., 85.}, Away[] = {860., 860., 1200.}, High[] = {60., 60., 620.};
        const FVector Fore = Him.Going.IsNearlyZero(50.) ? FRotator(0., Him.Yaw, 0.).Vector() : Him.Going.GetSafeNormal2D();
        Shot.From = He + Fore.RotateAngleAxis(Begins[Step] * Side, FVector::UpVector) * Away[Step] + Up(High[Step]);
        Shot.To = He + Fore.RotateAngleAxis(Ends[Step] * Side, FVector::UpVector) * (Away[Step] - 80.) + Up(High[Step] + 30.);
        Shot.bWatches = true;
        Shot.FovFrom = 50.f;
        Shot.FovTo = 44.f;
        Shot.Blur = .003f;
        Shot.Hand = .7f;
        return true;
    }
    if (Step > 1) return false;
    const FVector Fore = FRotator(0., Him.Yaw, 0.).Vector(), Beside(-Fore.Y, Fore.X, 0.);
    Shot.From = Step == 0 ? He - Fore * 150. + Beside * Side * 90. + Up(330.) : He + Beside * Side * 330. + Up(45.);
    Shot.To = Step == 0 ? He - Fore * 230. + Beside * Side * 170. + Up(720.) : He + Beside * Side * 450. + Up(75.);
    Shot.LookFrom = Shot.LookTo = He + Up(35.);
    Shot.FovFrom = 52.f;
    Shot.FovTo = 48.f;
    Shot.Blur = .004f;
    Shot.Hand = .35f;
    return true;
}

bool OnWheels(const APawn* Pawn)
{
    const APalmVehicle* const Ride = Cast<APalmVehicle>(Pawn);
    return Ride && (Ride->GetVehicleKind() == EPalmVehicleKind::Car || Ride->GetVehicleKind() == EPalmVehicleKind::Bike);
}
}

bool UPalmDirector::Cuts() { return CVarShots.GetValueOnGameThread() != 0 && PalmCut::IsOn(); }

bool UPalmDirector::Follow(APlayerController& PC, const AActor& InHim, bool bDrives, bool bMay, bool bMoments)
{
    UPalmDirector* const Self = Of(PC.GetWorld());
    if (!Self) return false;
    if (CVarShots.GetValueOnGameThread() == 0)
    {
        if (Self->bFilms) Self->Home(PC, TEXT("off"), 3.);
        return false;
    }
    Self->Asked = bMay ? &InHim : nullptr;
    Self->bAskedCar = bDrives;
    Self->bAskedMoments = bMoments;
    Self->AskedFrame = GFrameCounter;
    if (!bMay && !Self->Only.IsValid() && !Self->bMoment && Self->bFilms && !Self->Twin.IsValid()) Self->Home(PC, TEXT("game"), PalmCut::IsOn() ? 1. : 3.);
    return true;
}

void UPalmDirector::Leave(APlayerController& PC)
{
    UPalmDirector* const Self = Of(PC.GetWorld());
    if (!Self) return;
    Self->Asked = nullptr;
    if (Self->Twin.IsValid()) return;           // he has his own view already
    Self->Only = nullptr;
    Self->bDue = false;
    if (Self->bFilms) Self->Home(PC, TEXT("game"), 3.);
    Self->Tally.Say(TEXT("end"));
}

// hero, or the nearest car, police car or walker.
const AActor* UPalmDirector::Named(const FString& Who) const
{
    const APlayerController* const PC = GetWorld()->GetFirstPlayerController();
    const APawn* const Pawn = PC ? PC->GetPawn() : nullptr;
    if (!Pawn) return nullptr;
    const AActor* Best = nullptr;
    double Least = FMath::Square(7000.);
    const auto Nearer = [&](const AActor* Each)
    {
        const double Away = FVector::DistSquared2D(Each->GetActorLocation(), Pawn->GetActorLocation());
        if (Away < Least) { Least = Away; Best = Each; }
    };
    if (Who == TEXT("car"))
    {
        for (const float Pace : {24.f, 8.f})       // one that is well under way, if there is one
            if (!Best) for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(GetWorld()))
                if (const APalmVehicle* const Car = Each.Get(); Car && Car != Pawn && Car->IsInTraffic() && Car->GetSpeedKmh() > Pace) Nearer(Car);
    }
    else if (Who == TEXT("police"))
    {
        Least = FMath::Square(12000.);
        for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(GetWorld()))
            if (const APalmVehicle* const Car = Each.Get(); Car && Car != Pawn && !Car->IsHidden() && Car->GetSpeedKmh() > 8.f && IsPatrol(*Car)) Nearer(Car);
    }
    else if (Who == TEXT("ped"))
    {
        for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(GetWorld()))
            if (const ACharacter* const Person = Each.Get(); Person && Person != Pawn && !Person->IsHidden() && !Cast<AGulfCharacter>(Person)) Nearer(Person);
    }
    else Best = Pawn;
    return Best;
}

bool UPalmDirector::Try(EKind Kind, const FString& Who, float Seconds, double Side)
{
    APlayerController* const PC = GetWorld()->GetFirstPlayerController();
    const AActor* const Best = Kind == EKind::Count || CVarShots.GetValueOnGameThread() == 0 ? nullptr : Named(Who);
    if (!PC || !Best) return false;
    if (Twin.IsValid() && bFilms && !bMoment)       // here it runs on until the next one is there
    {
        Plan = FPlan();
        Why = nullptr;
        Urgent = 0.;
        Until = Clock;
    }
    else Home(*PC, TEXT("asked"), 0.);      // the picture that runs would stand still while it thinks about this one
    Only = Best;
    OnlyKind = Kind;
    OnlySeconds = Seconds;
    OnlySide = Side;
    OnlyEnds = 0.;
    bOnlyDue = true;
    Failed = 0;
    return true;
}

bool UPalmDirector::Go(const FShot& Shot, const FString& Who)
{
    UWorld* const World = GetWorld();
    APlayerController* const PC = World->GetFirstPlayerController();
    const AActor* const Best = CVarShots.GetValueOnGameThread() == 0 ? nullptr : Named(Who);
    if (!PC || !Best) return false;
    // Nobody chooses this way but who wrote it, so it is only told where it goes through something.
    for (int32 I = 0; I <= 12; ++I)
    {
        const FVector P = FMath::Lerp(Shot.From, Shot.To, I / 12.);
        if (!World->OverlapBlockingTestByChannel(P, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(25.f))) continue;
        UE_LOG(LogPalmDirector, Display, TEXT("PALM_SHOT blocked part=%.2f at=(%.0f,%.0f,%.0f)"), I / 12., P.X, P.Y, P.Z);
        break;
    }
    Home(*PC, TEXT("asked"), 0.);
    Only = Best;
    OnlyKind = EKind::Path;
    OnlySide = OnlyEnds = 0.;
    Failed = 0;
    Watch(*Best, Best->IsA<APalmVehicle>(), 0.f);
    Plan = FPlan();
    Plan.Chosen = Shot;
    Plan.Best = 9.f;
    Why = TEXT("asked");
    if (CutTo(*PC)) return true;
    Only = nullptr;
    Home(*PC, TEXT("none"), 2.5);
    return false;
}

bool UPalmDirector::Switch(APlayerController& PC)
{
    UPalmDirector* const Self = Of(PC.GetWorld());
    if (!Self || Self->Twin.IsValid() || !OnWheels(PC.GetPawn()) || CVarShots.GetValueOnGameThread() == 0 || CVarKey.GetValueOnGameThread() == 0) return false;
    Self->bRides = !Self->bRides;
    UE_LOG(LogPalmDirector, Display, TEXT("PALM_SHOT ride %s"), Self->bRides ? TEXT("on") : TEXT("off"));
    if (!Self->bRides && Self->bFilms && !Self->Only.IsValid()) Self->Home(PC, TEXT("key"), 3.);
    Self->Until = Self->Clock;
    return true;
}

// ---- the great moments

void UPalmDirector::Listen(const APlayerController& PC, bool bBySelf)
{
    const APawn* const Pawn = PC.GetPawn();
    const AActor* const View = PC.GetViewTarget();
    const int32 May = CVarMoments.GetValueOnGameThread();
    const bool bFree = May != 0 && Pawn && (!bBySelf || bAskedMoments) && !Only.IsValid() && !FPalmWeaponWheel::Holds() && (Twin.IsValid() || View == Pawn || (bFilms && View == Camera.Get()));      // a script or a page has the picture otherwise
    PalmCity::Since(GetWorld(), Seen, [&](const FPalmEvent& E)
    {
        const bool bHouse = E.Kind == EPalmEvent::Collapse;
        const bool bGreater = bHouse && Moment.Kind != EPalmEvent::Collapse;           // it does not wait for the blast that brought it down
        if (!bFree || ((bDue || bMoment || Clock < LastMoment + 12.) && !bGreater)) return;
        const double Away = FVector::Dist2D(E.Where, Pawn->GetActorLocation());
        Reacts(E, Pawn->GetActorLocation());
        if (E.Kind == EPalmEvent::Crash && Clock < MeetsAt + 1.6 && bFilms)          // it was there before it happened, and stays
        {
            const FPace Pace = PaceOf(E.Kind);
            if (UPalmLens* const Lens = UPalmLens::Of(GetWorld()); Lens && !Twin.IsValid()) Lens->Slow(Pace.Rate, Pace.Slow, Pace.Name);
            LastMoment = Clock;
            return;
        }
        if (E.Kind == EPalmEvent::Blast ? Away < 700. || Away > 6000. : E.Kind == EPalmEvent::Crash ? Quick < (Twin.IsValid() ? 850. : 1530.) || !OnWheels(Pawn) : bHouse ? Away > 10000. : E.Kind != EPalmEvent::Down) return;
        if (!bBySelf && May < 2 && !Twin.IsValid())
        {
            if (bRides || (bIdle && bFilms)) return;            // his hands are on the wheel, though the film camera has the picture; or he gets his own view back in this very frame
            const FPace Pace = PaceOf(E.Kind);
            if (UPalmLens* const Lens = UPalmLens::Of(GetWorld()); Lens && Lens->Slow(Pace.Rate, Pace.Slow * .7f, Pace.Name)) LastMoment = Clock;       // only with palm.Lens.Slow 2
            return;
        }
        Moment.Kind = E.Kind;
        Moment.Where = E.Where;
        Moment.Frame = GFrameCounter;
        Moment.Try = 0;
        Moment.Hand = FMath::RandBool() ? 1. : -1.;
        bDue = true;
    });
}

// There is room for the camera at both ends of its way, and it sees the thing.
bool UPalmDirector::Suits(const FShot& Shot, const FVector& Sees, const AActor* But) const
{
    const UWorld& World = *GetWorld();
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmMoment), false, But);
    const FCollisionShape Ball = FCollisionShape::MakeSphere(30.f);
    if (PalmCut::IsOn() && (Greens.In(Shot.From, 30.) || Greens.In(Shot.To, 30.))) return false;
    if (World.OverlapBlockingTestByChannel(Shot.From, FQuat::Identity, ECC_Visibility, Ball, Query) || World.OverlapBlockingTestByChannel(Shot.To, FQuat::Identity, ECC_Visibility, Ball, Query)) return false;
    FHitResult Hit;
    return !World.LineTraceSingleByChannel(Hit, Shot.From, Sees, ECC_Visibility, Query) || Cast<ACharacter>(Hit.GetActor()) || Hit.Distance > FVector::Dist(Shot.From, Sees) - 600.;
}

bool UPalmDirector::Stage(APlayerController& PC)
{
    const APawn* const Pawn = PC.GetPawn();
    if (!Pawn) { bDue = false; return false; }
    if (Him.Who != Pawn) Watch(*Pawn, Pawn->IsA<APalmVehicle>(), 0.f);      // while he made trouble nobody has looked at him
    Greens.Around(Him.At);
    const FPace Pace = PaceOf(Moment.Kind);
    const bool bBlast = Moment.Kind == EPalmEvent::Blast;
    for (int32 Look = 0; Look < 2; ++Look)
    {
        FShot Shot;
        if (!StandFor(Moment.Kind, Moment.Try, Moment.Hand, Moment.Where, Him, Shot))
        {
            bDue = false;
            LastMoment = Clock - 9.;
            UE_LOG(LogPalmDirector, Display, TEXT("PALM_SHOT none tried=%d why=moment what=%s"), Moment.Try, Pace.Name);
            return false;
        }
        const bool bBefore = bBlast && Moment.Try++ / 2 == 0;       // the one with him before the fire has to show him, too
        if (!bBlast) ++Moment.Try;
        if (!Suits(Shot, bBlast ? Moment.Where + FVector(0., 0., 120.) : Moment.Kind == EPalmEvent::Collapse ? Moment.Where : Him.Heart(), Pawn)) continue;
        if (bBefore && !Suits(Shot, Him.Heart() + FVector(0., 0., 20.), Pawn)) continue;
        bDue = false;
        Plan = FPlan();
        Plan.Chosen = Shot;
        Plan.Best = 9.f;
        Why = Pace.Name;
        if (!CutTo(PC)) return false;
        bMoment = true;
        LastMoment = Clock;
        UPalmLens* const Lens = UPalmLens::Of(GetWorld());
        const bool bOften = PalmCut::IsOn() && Clock < SlowAt + 30. && Moment.Kind != EPalmEvent::Collapse;         // the third one in a minute is a habit
        const bool bSlow = !bOften && !Twin.IsValid() && Lens && Lens->Slow(Pace.Rate, Pace.Slow, Pace.Name);
        if (bSlow) SlowAt = Clock;
        UE_LOG(LogPalmDirector, Display, TEXT("PALM_SHOT moment what=%s m=%.1f rate=%.2f place=%d"), Pace.Name, FVector::Dist(Shot.From, Moment.Where) * .01, bSlow ? Pace.Rate : 1.f, Moment.Try);
        return true;
    }
    return false;
}

// The figure that sits at the wheel, and that climbs in and out for him: his head, and how he is turned.
static bool Climbs(const APalmVehicle& Car, FVector& OutHead, double& OutYaw)
{
    static const FName Head(TEXT("head"));
    const FPalmCarStance Stance = FPalmCarStance::Of(Car);
    if (!Stance.Figure || !Stance.Figure->DoesSocketExist(Head)) return false;
    OutHead = Stance.Figure->GetSocketLocation(Head);
    OutYaw = Stance.Figure->GetComponentRotation().Yaw + 90.;
    return true;
}

// The door he is about to get out by is in that picture, and so is he when he stands before it: on this side of the car, near enough, and with nothing between.
static bool ShowsDoor(const APalmVehicle& Car, const FSubject& Him, EKind Kind, const FVector& Eye, const FRotator& Way, float Fov)
{
    if (Kind == EKind::Door) return true;
    if (Kind == EKind::Low || Kind == EKind::Mount) return false;           // a wheel
    double Flank = -1.;
    const FVector Door = PalmCut::DoorFor(Car, Him, &Flank), Steps = Door + FRotator(0., Car.GetActorRotation().Yaw, 0.).RotateVector(FVector(0., Flank * 45., 0.));
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmDirector), false, Car.GetDriverCharacter());
    int32 Seen = 0;
    for (const double Tall : {150., 100., 45.})
    {
        const FVector P(Steps.X, Steps.Y, Him.At.Z - Him.Drop + Tall), To = Way.UnrotateVector(P - Eye);
        const double Broad = To.X * FMath::Tan(FMath::DegreesToRadians(Fov * .5));
        if (To.X < 80. || Broad > 800. || FMath::Abs(To.Y) > Broad * .96 || FMath::Abs(To.Z) > Broad * .5625) continue;
        FHitResult Hit;
        Seen += !Car.GetWorld()->LineTraceSingleByChannel(Hit, Eye, P, ECC_Visibility, Query);
    }
    return Seen > 1;
}

// That point goes so far in so many seconds: is it in the body of the car by then, or in it now? Wider: as if the car were so many cm bigger on every side.
static bool Enters(const APalmVehicle& Car, const FVector& P, const FVector& Goes, double In, double Wider)
{
    const FVector Hull = Car.GetHullExtentOld(), Half = Hull * (.5 / .43);         // that one is a little less than the car
    const double Middle = Hull.Z + 19., Tall = Middle / .48, Roof = Tall - 14.;     // above the road. A camera that goes along beside him may glide close over the roofs of a row of parked ones
    const FTransform& Frame = Car.GetActorTransform();
    const FVector From = Frame.InverseTransformPositionNoScale(P) + FVector(0., 0., Middle), To = From + Frame.InverseTransformVectorNoScale(Goes - Car.GetActorForwardVector() * (Car.GetSignedSpeed() * In));
    const auto Through = [&](double Rear, double Front, double Top)
    {
        return FMath::LineBoxIntersection(FBox(FVector(-Rear - Wider, -Half.Y - Wider, 0.), FVector(Front + Wider, Half.Y + Wider, Top)), From, To, To - From);
    };
    return Through(Half.X, Half.X, Tall < 200. ? Tall * .64 : Roof) || Through(Half.X * (Tall < 165. ? .6 : 1.), Half.X * .4, Roof);        // over a bonnet and a boot there is room for a lens
}

// The other car in whose body that place is, or will be: all there is to be seen from in there is dark, or a blur.
static const APalmVehicle* Swallows(const APalmVehicle& His, const FVector& P, const FVector& Goes, double In, double Wider)
{
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(His.GetWorld()))
    {
        const APalmVehicle* const Car = Each.Get();
        if (Car && Car != &His && !Car->IsHidden() && Car->GetVehicleKind() == EPalmVehicleKind::Car && FVector::DistSquared(Car->GetActorLocation(), P) < FMath::Square(3000.) && Enters(*Car, P, Goes, In, Wider)) return Car;
    }
    return nullptr;
}

bool UPalmDirector::Watch(const AActor& Who, bool bCar, float WorldStep)
{
    FVector P = Who.GetActorLocation();
    double Yaw = Who.GetActorRotation().Yaw;
    // From the key on he himself is left behind where he stood, and hidden: whom one sees walk to the door is somebody else.
    if (!bCar && Him.Who == &Who && Who.IsHidden())
        if (const APalmVehicle* const Car = Boards()) if (FVector Head; Car->IsBoarding() && Climbs(*Car, Head, Yaw)) P = Head - FVector(0., 0., 70.);
    const APalmVehicle* const Ride = Cast<APalmVehicle>(&Who);
    const bool bSame = Him.Who == &Who;
    const bool bJump = bSame && FVector::DistSquared(P, Him.At) > FMath::Square(FMath::Max(900., 9000. * WorldStep));
    if (!bSame || bJump)
    {
        Him = FSubject();
        Him.Who = &Who;
        Him.bCar = bCar;
        Him.At = P;
        Him.Yaw = Yaw;
        Him.Going = Ride ? Ride->GetActorForwardVector() * Ride->GetSignedSpeed() : Who.GetVelocity();
        if (Ride) { Him.Half = Ride->GetHullExtentOld(); Him.Drop = Him.Half.Z; }
        else if (const ACharacter* const Person = Cast<ACharacter>(&Who)) Him.Drop = Person->GetSimpleCollisionHalfHeight();
        StillFor = MovesFor = WasStill = 0.;
        Plan = FPlan();
        return !bJump;
    }
    if (WorldStep > 1.e-4f)
    {
        const double Soon = 1. - FMath::Exp(-WorldStep / .14);
        const FVector Went = Him.Going;
        Him.Going += ((P - Him.At) / WorldStep - Him.Going) * Soon;
        Him.Push += (((Him.Going - Went) / WorldStep).GetClampedToMaxSize(1600.) - Him.Push) * (1. - FMath::Exp(-WorldStep / .1));
        Him.Turning += (FMath::FindDeltaAngleDegrees(Him.Yaw, Yaw) / WorldStep - Him.Turning) * Soon;
        Him.At = P;
        Him.Yaw = Yaw;
        if (Him.Moves()) { if (MovesFor == 0.) WasStill = StillFor; MovesFor += WorldStep; StillFor = 0.; }
        else { StillFor += WorldStep; MovesFor = 0.; }
    }
    return true;
}

bool UPalmDirector::Idles(const APlayerController& PC, bool bBySelf, float Step)
{
    static const bool bScripted = [] { FString Script; return FParse::Value(FCommandLine::Get(), TEXT("PalmPlaytest="), Script); }();
    if (CVarShots.GetValueOnGameThread() == 0 || CVarIdle.GetValueOnGameThread() < (bScripted ? 2 : 1) || bBySelf || bRides || Only.IsValid() || Twin.IsValid()) { Untouched = 0.; return false; }
    float X = 0.f, Y = 0.f;
    PC.GetInputMouseDelta(X, Y);
    bool bTouches = PC.IsInputKeyDown(EKeys::AnyKey) || PC.WasInputKeyJustPressed(EKeys::AnyKey) || FMath::Abs(X) + FMath::Abs(Y) > .01f;
    for (const EControllerAnalogStick::Type Stick : {EControllerAnalogStick::CAS_LeftStick, EControllerAnalogStick::CAS_RightStick})
    {
        PC.GetInputAnalogStickState(Stick, X, Y);
        bTouches |= FMath::Abs(X) + FMath::Abs(Y) > .3f;
    }
    const APalmController* const Palm = Cast<APalmController>(&PC);
    const AGulfCharacter* const Hero = Palm ? Palm->GetHero() : nullptr;
    const APawn* const Pawn = PC.GetPawn();
    const APalmVehicle* const Ride = Cast<APalmVehicle>(Pawn);
    const bool bStands = Hero && !Hero->IsDead() && !Hero->IsSwimmingNow() && Hero->GetWantedLevel() == 0 && (Ride ? OnWheels(Ride) && FMath::Abs(Ride->GetSignedSpeed()) < 60.f : Pawn == Hero && Hero->GetVelocity().SizeSquared() < 400.);
    const bool bHurt = Hero && Hero->GetHealth() < WasWell - .01f;
    WasWell = Hero ? Hero->GetHealth() : 0.f;
    Untouched = bTouches || bHurt || !bStands || FPalmWeaponWheel::Holds() || PalmCity::QuietFor(this) < 15. ? 0. : Untouched + Step;
    return Untouched > FMath::Max(3.f, CVarIdleAfter.GetValueOnGameThread());
}

void UPalmDirector::Light(double In)
{
    SunAt = Clock;
    bShade = false;
    Him.Sun = FVector::ZeroVector;
    const AActor* const Who = Him.Who.Get();
    if (!Who || CVarSun.GetValueOnGameThread() == 0 || PalmCity::Dark(this) > .5f) return;
    UWorld* const World = GetWorld();
    const auto Shines = [](const UDirectionalLightComponent* Its) { return Its && Its->IsVisible() && Its->Intensity > .05f && Its->GetOwner() && !Its->GetOwner()->IsHidden(); };
    if (!Shines(Sun.Get()))
    {
        // The strongest that shines: the light of the map marks none of them as the sun of the sky.
        Sun = nullptr;
        for (TActorIterator<ADirectionalLight> It(World); It; ++It)
            if (UDirectionalLightComponent* const Its = Cast<UDirectionalLightComponent>(It->GetLightComponent()); Shines(Its) && (!Sun.IsValid() || Its->Intensity > Sun->Intensity)) Sun = Its;
    }
    if (!Sun.IsValid()) return;
    const FVector To = -Sun->GetForwardVector();
    if (To.Z < .02) return;                             // it is down
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmSun), false, Who);
    if (const APalmVehicle* const Ride = Cast<APalmVehicle>(Who)) Query.AddIgnoredActor(Ride->GetDriverCharacter());
    FHitResult Hit;
    const FVector At = Him.Heart() + Him.Going * In + FVector(0., 0., 60.);
    bShade = World->LineTraceSingleByChannel(Hit, At, At + To * 30000., ECC_Visibility, Query) && !Cast<APalmVehicle>(Hit.GetActor()) && !Cast<ACharacter>(Hit.GetActor());
    if (!bShade) Him.Sun = To;
}

// Begins to look for the next picture, for so many seconds from now.
void UPalmDirector::Ask(const TCHAR* Reason, double Lead)
{
    if (const AActor* const Who = Him.Who.Get(); Who && Him.bCar)
    {
        FHitResult Floor;
        const FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmDirector), false, Who);
        if (GetWorld()->LineTraceSingleByObjectType(Floor, Him.At, Him.At - FVector(0., 0., 300.), FCollisionObjectQueryParams(ECC_WorldStatic), Query)) Him.Drop = Him.At.Z - Floor.ImpactPoint.Z;
    }
    Light(FMath::Clamp(Lead, 0., Early));
    Before.Wish = Only.IsValid() ? OnlySide : 0.;
    Before.Left = Only.IsValid() ? double(OnlySeconds) : 0.;
    Offer(Plan, Him, Before, Reason, FMath::Clamp(Lead, 0., Early), Only.IsValid() ? OnlyKind : EKind::Count);
    if (Only.IsValid() && OnlySeconds > 0.f) for (FShot& Each : Plan.Tries) Each.Seconds = OnlySeconds;
    if (bIdle && !Only.IsValid()) for (FShot& Each : Plan.Tries) Each.Seconds *= 1.5f;       // nobody is in a hurry
    if (bRides && !Only.IsValid()) for (FShot& Each : Plan.Tries) if (Each.bWorld) Each.Seconds = FMath::Min(Each.Seconds, 3.f);      // who steers wants to see where he goes
    Plan.Made = Clock;
}

bool UPalmDirector::CanUse() const
{
    if (!Plan.bReady || !Plan.Found() || Clock > Plan.Made + Plan.Lead + 1.) return false;
    if (Plan.bCuts && Plan.Chosen.Mix > 0.f && Him.Mate.IsZero()) return false;             // the other one of the two has gone
    if (Plan.bCuts && (Him.bTalks || Him.bBoards)) return true;             // it does not matter where he goes
    if (IsWhy(Why, TEXT("crash"))) return Clock < MeetsAt + .55;
    // It stands before him still, and he goes that way still.
    const FVector To = Plan.Chosen.From - Him.At;
    return !Plan.Chosen.bWorld || !Him.Moves() || FVector::DotProduct(To, Him.Going.GetSafeNormal2D()) > FMath::Max(300., .8 * Him.Going.Size2D());
}

void UPalmDirector::Show(const FVector& At, const FRotator& Way, float Fov, bool bCut)
{
    ACameraActor* const Its = Camera.Get();
    if (!Its) return;
    Its->SetActorLocationAndRotation(At, Way);
    Its->GetCameraComponent()->SetFieldOfView(Fov);
    ShownAt = At;
    if (UPalmLens* const Lens = UPalmLens::Of(GetWorld()))
    {
        FPalmLensLook Look;
        const bool bHeSteers = bRides && !Only.IsValid() && !bMoment;
        Look.FocusCm = Rig.Sharp();
        Look.Blur = Rig.Shot().Blur;
        Look.Hand = Rig.Shot().Hand * (bHeSteers ? .5f : 1.f) * (PalmCut::IsOn() && !Only.IsValid() ? 1.f + .6f * Tense : 1.f);        // whoever holds it has to run, too
        const FShot& Runs = Rig.Shot();
        const bool bHim = Runs.Kind != EKind::Path || Runs.bWatches;
        if (bHim && !bCut && Clock > SunAt + .5) Light(0.);
        Look.Gain = bHim && bShade ? 1.2f : 1.f;
        Look.Bars = bHeSteers || Twin.IsValid() ? 0.f : 1.f;
        Look.bCut = bCut;
        Lens->Wish(Look);
    }
}

bool UPalmDirector::CutTo(APlayerController& PC)
{
    FRig Fresh;                             // the picture that runs goes on if this one is over before it has begun
    Fresh.Begin(Plan.Chosen, Him);
    if (bFilms) Fresh.After(Rig);
    if (PalmCut::IsOn() && (!Only.IsValid() || Plan.Chosen.Kind == EKind::Door)) Fresh.Cuts();          // by a door there are always two of them, he and the car, and the leaf hides nobody
    FVector At = FVector::ZeroVector;
    FRotator Way = FRotator::ZeroRotator;
    float Fov = 50.f;
    if (Fresh.Tick(Him, 0.f, At, Way, Fov) != nullptr) return false;
    APlayerController* const Screen = Twin.IsValid() ? Twin.Get() : &PC;
    const bool bOwn = Screen == &PC;        // it is the player's own picture that this takes away
    if (Asked.IsValid() || bRides || bIdle || !bOwn) Counts(At);
    if (bFilms) Rig.Say(Why ? Why : TEXT("cut"));
    Rig = Fresh;
    Rig.Say(nullptr);
    if (Only.IsValid() && OnlyEnds <= 0.) OnlyEnds = Clock + Rig.Left();
    if (!Camera.IsValid())
    {
        FActorSpawnParameters How;
        How.ObjectFlags |= RF_Transient;
        Camera = GetWorld()->SpawnActor<ACameraActor>(At, Way, How);
        if (!Camera.IsValid()) return false;
        Camera->GetCameraComponent()->bConstrainAspectRatio = false;
    }
    if (AHUD* const Hud = bOwn ? PC.GetHUD() : nullptr)
    {
        if (!bFilms) bHud = Hud->bShowHUD;
        Hud->bShowHUD = false;
    }
    Show(At, Way, Fov, true);
    Screen->SetViewTarget(Camera.Get());
    if (Screen->PlayerCameraManager) Screen->PlayerCameraManager->SetGameCameraCutThisFrame();
    bFilms = true;
    bOnlyDue = false;
    if (bOwn) PalmCity::Write(GetWorld()).bFilmed = true;
    ++Outside;
    Failed = Before.Misses = 0;
    const EKind Kind = Plan.Chosen.Kind;
    Before.Earlier = Before.Last;
    Before.Last = Kind;
    Before.UsedAt[int32(Kind)] = ++Before.Cuts;
    Before.Way = (At - Him.Heart()).GetSafeNormal2D();
    const bool bSides = Kind == EKind::Kerb || Kind == EKind::Tele || Kind == EKind::Low;
    Before.Side = bSides && Him.Moves() ? FVector::CrossProduct(Him.Going.GetSafeNormal2D(), Before.Way).Z : 0.;
    UE_LOG(LogPalmDirector, Display, TEXT("PALM_SHOT cut kind=%s who=%s m=%.1f fov=%.0f s=%.1f score=%.1f why=%s"), PalmShots::Name(Kind), Him.bCar ? TEXT("car") : TEXT("walker"),
        FVector::Dist(At, Him.Heart()) * .01, Fov, Plan.Chosen.Seconds, Plan.Best, Why ? Why : TEXT("-"));
    Plan = FPlan();
    Why = nullptr;
    Urgent = 0.;
    FlipsAt = -1.;
    return true;
}

void UPalmDirector::Home(APlayerController& PC, const TCHAR* Reason, double Seconds)
{
    Until = Clock + (Twin.IsValid() ? 0. : Seconds);
    Plan = FPlan();
    Why = nullptr;
    Urgent = 0.;
    Outside = 0;
    Before.Last = EKind::Count;             // his own view lies between
    Before.Side = 0.;
    Before.Size = Before.SizeBefore = INDEX_NONE;
    Before.bReacts = false;
    Scene = PalmCut::EScene::Count;
    bOnlyDue = false;
    bMoment = false;
    if (!bFilms) return;
    bFilms = false;
    Rig.Say(Reason);
    if (Twin.IsValid())         // there is nothing to give back, and the next frame has another picture
    {
        Tally.Hidden += Rig.Hidden();
        Tally.Crowded += Rig.Crowded();
        return;
    }
    PalmCity::Write(GetWorld()).bFilmed = false;
    if (AHUD* const Hud = PC.GetHUD()) Hud->bShowHUD = bHud;
    if (UPalmLens* const Lens = UPalmLens::Of(GetWorld())) Lens->Cut();
    UE_LOG(LogPalmDirector, Display, TEXT("PALM_SHOT cut kind=own why=%s"), Reason);
    Tally.Hidden += Rig.Hidden();
    Tally.Crowded += Rig.Crowded();
    // While he gets into a car it is the car that is looked at, and he himself is hidden. What the game wanted before that is long over.
    const APawn* const Pawn = PC.GetPawn();
    AActor* const Looks = Theirs.IsValid() && Pawn && TheirsWith == Pawn && Pawn->IsHidden() ? Theirs.Get() : PC.GetPawn();
    Theirs = nullptr;
    if (PC.GetViewTarget() != Camera.Get()) return;         // the game has taken it already
    PC.SetViewTarget(Looks);
    if (PC.PlayerCameraManager) PC.PlayerCameraManager->SetGameCameraCutThisFrame();
}

void UPalmDirector::Twins(APlayerController& PC)
{
    APlayerController* const Now = UPalmTwin::Eye(GetWorld());
    if (Now == Twin.Get() && (Now || !Twin.IsStale())) return;
    Only = nullptr;
    bRides = bIdle = bDue = false;
    if (Twin.IsStale()) bFilms = false;     // that picture went with its controller, and the player has had his own all the time
    Home(PC, TEXT("twin"), 3.);
    Twin = Now;
    Until = Clock + (Now ? 0. : 3.);
    Him.Who = nullptr;
}

void UPalmDirector::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    UWorld* const World = GetWorld();
    APlayerController* const PC = World->GetFirstPlayerController();
    if (!PC) return;
    Twins(*PC);
    const bool bTwin = Twin.IsValid();
    const APalmController* const Palm = Cast<APalmController>(PC);
    if (World->IsPaused() || (Palm && Palm->GetScreen() != EPalmScreen::Playing))
    {
        bDue = false;
        if (!bFilms || bTwin) return;
        Only = nullptr;
        return Home(*PC, TEXT("menu"), 3.);
    }
    const float Step = float(FMath::Min(FApp::GetDeltaTime(), .1));
    Clock += Step;

    const APawn* const Pawn = PC->GetPawn();
    const bool bBySelf = GFrameCounter <= AskedFrame + 2, bShots = CVarShots.GetValueOnGameThread() != 0;
    if (const APalmVehicle* const Ride = Cast<APalmVehicle>(Pawn)) Quick = FMath::Max(FMath::Abs(double(Ride->GetSignedSpeed())), Quick * FMath::Exp(-Step / .5));
    else Quick = 0.;
    if (bShots) Listen(*PC, bBySelf);
    if (bRides && (!bShots || !OnWheels(Pawn) || PC->WasInputKeyJustPressed(EKeys::V) || PC->WasInputKeyJustPressed(EKeys::C)))
    {
        bRides = false;
        if (bFilms && !Only.IsValid() && !bMoment) Home(*PC, TEXT("key"), 3.);
    }

    const bool bEdit = PalmCut::IsOn() || bTwin;
    if (bEdit) Greens.Look(*World);
    if (bBySelf || bRides || bIdle || bTwin)
    {
        (bFilms ? Tally.Film : Tally.Own) += Step;
        if (bFilms && Lit < .15f) Tally.Black += Step;
        if (Tally.Film + Tally.Own > 30.) Tally.Say(TEXT("30s"));
    }

    if (const bool bNow = Idles(*PC, bBySelf, Step); bNow != bIdle)
    {
        bIdle = bNow;
        UE_LOG(LogPalmDirector, Display, TEXT("PALM_SHOT idle %s"), bIdle ? TEXT("on") : TEXT("off"));
        if (bIdle) Until = Clock + Early;
        else if (bFilms && !Only.IsValid() && !bMoment) Home(*PC, TEXT("key"), 3.);
    }

    // ---- a great moment
    if (bMoment)
    {
        if (!Pawn || !bShots || (!bTwin && PC->GetViewTarget() != Camera.Get())) return Home(*PC, TEXT("taken"), 3.);
        const bool bThere = Watch(*Pawn, Pawn->IsA<APalmVehicle>(), World->GetDeltaSeconds());
        if (bDue && GFrameCounter > Moment.Frame && Stage(*PC)) return;
        FVector At = FVector::ZeroVector;
        FRotator Way = FRotator::ZeroRotator;
        float Fov = 50.f;
        const TCHAR* Over = Rig.Tick(Him, Step, At, Way, Fov);
        if (!Over && bEdit && PalmShots::Beats() && Moment.Kind == EPalmEvent::Crash && Him.bCar && Him.Going.Size2D() < 140.)
            if (const APalmVehicle* const Ride = Cast<APalmVehicle>(Pawn); Rig.Age() > 1.5 || (Ride && Ride->IsBoarding())) Over = TEXT("time");       // the blow has been seen: what it has done is the next picture, or how he gets out
        if (Over || (!bThere && Rig.Shot().bWatches))
        {
            if (!bEdit || !bThere || !((bBySelf && Asked.IsValid()) || bRides || bIdle || bTwin)) return Home(*PC, Over ? Over : TEXT("moved"), 2.);
            bMoment = false;                // and the film goes on: his face, and then what has become of the place
            Before.bReacts = true;
            Why = TEXT("after");
            Plan = FPlan();
        }
        return Show(At, Way, Fov, false);
    }
    if (bDue && GFrameCounter > Moment.Frame && Stage(*PC)) return;        // not in the frame of the blast itself, which has enough to do

    const AActor* Who = nullptr;
    bool bCar = false;
    if (Only.IsValid()) { Who = Only.Get(); bCar = Who->IsA<APalmVehicle>(); }
    else if (bBySelf) { Who = Asked.Get(); bCar = bAskedCar; }
    else if (bRides) { Who = Pawn; bCar = true; }
    else if (bIdle) { Who = Pawn; bCar = Pawn && Pawn->IsA<APalmVehicle>(); }
    if (bTwin && !Who) { Who = Pawn; bCar = Pawn && Pawn->IsA<APalmVehicle>(); }
    if (!Who || !bShots || (Only.IsValid() && UPalmMapStage::Cover(World) > 0.f))
    {
        Only = nullptr;
        if (bFilms) Home(*PC, TEXT("nobody"), 3.);
        else Home(*PC, TEXT("nobody"), FMath::Max(Until - Clock, bEdit ? .9 : 2.));      // nothing of the last plan is left, nor the reason for it
        Him.Who = nullptr;                                  // where he is next time is no leap
        return;
    }
    if (bTwin) Retaken = 0;
    else if (bFilms && PC->GetViewTarget() != Camera.Get())      // the game has taken the picture, or a script has
    {
        // Whoever gets in or out is given his own view by the car. The film goes on all the same, and no frame of that is seen.
        const bool bBack = bEdit && bBySelf && !Only.IsValid() && Camera.IsValid() && Cast<APawn>(PC->GetViewTarget()) && ++Retaken < 5;
        if (!bBack)
        {
            Only = nullptr;
            return Home(*PC, TEXT("taken"), 3.);
        }
        Theirs = PC->GetViewTarget();
        TheirsWith = Pawn;
        PC->SetViewTarget(Camera.Get());
    }
    else Retaken = 0;
    if (const AActor* const View = PC->GetViewTarget(); !bTwin && !bFilms && !Only.IsValid() && View && !View->IsA<APawn>())
    {
        Home(*PC, TEXT("taken"), FMath::Max(Until - Clock, 2.));       // a script has put up a camera of its own: no cut away from that
        Him.Who = nullptr;
        return;
    }
    const bool bOther = Him.Who != Who;                     // or he whom it filmed is gone
    if (bOnlyDue && !Only.IsValid()) Home(*PC, TEXT("gone"), 2.);   // the one of Try went away before the cut
    const AGulfCharacter* const Hero = Palm ? Palm->GetHero() : nullptr;
    // The same man, who has got into his car or out of it.
    const bool bSame = bEdit && bFilms && bOther && (bBySelf || bTwin) && !Only.IsValid() && Him.Who.IsValid() && (Him.Who == Hero ? bCar : Who == Hero);
    const bool bThere = Watch(*Who, bCar, World->GetDeltaSeconds());
    Him.bChased = !Only.IsValid() && Hero && Hero->GetWantedLevel() >= (bEdit ? 1 : 2);
    Lanterns();
    Greens.Around(Him.At);
    Him.Greens = bEdit ? &Greens : nullptr;
    if (bEdit) Knows(bBySelf, Hero ? Hero->GetWantedLevel() : 0, Step);
    if (bSame) Rig.Hands(Him);
    const bool bOwnWay = bFilms && Rig.Shot().Kind == EKind::Path && !Rig.Shot().bWatches;      // where he is does not matter to it
    if ((!bThere && !bOwnWay) || (bFilms && bOther && !bSame && !Only.IsValid()))
    {
        Only = nullptr;
        return Home(*PC, bThere ? TEXT("other") : TEXT("moved"), 2.);
    }
    if (bTwin && !bFilms)       // there is always a picture on the right: from behind him, until there is a better one
    {
        const TWeakObjectPtr<const AActor> Wanted = Only;
        const bool bWanted = bOnlyDue;
        Only = nullptr;
        Plan = FPlan();
        Plan.Chosen = PalmCut::Trail(Him);
        Plan.Best = 0.f;
        Why = TEXT("twin");
        CutTo(*PC);
        Plan = FPlan();
        Why = nullptr;
        Only = Wanted;
        bOnlyDue = bWanted;
        Until = Clock;
        return;
    }
    if (bEdit) return Edit(*PC, Step);

    // ---- the picture that runs
    const int32 Most = (bRides || bIdle) && !bBySelf ? MAX_int32 : Him.bChased ? 4 : 3;
    if (bFilms && !bOnlyDue)
    {
        FVector At = FVector::ZeroVector;
        FRotator Way = FRotator::ZeroRotator;
        float Fov = 50.f;
        const EKind Kind = Rig.Shot().Kind;
        const TCHAR* Over = Rig.Tick(Him, Step, At, Way, Fov);
        Show(At, Way, Fov, false);
        if (Only.IsValid())
        {
            if (Over) { Only = nullptr; Home(*PC, Over, 3.); }
            return;
        }
        if (!Over && Rig.Age() > 2.2)
        {
            const bool bStands = Rig.Shot().bWorld;
            if (bCar && bStands && FMath::Abs(Him.Turning) > 25. && Him.Going.Size2D() > 400.) Over = TEXT("turn");
            else if (StillFor > 1.5 && StillFor < 3. && Kind != EKind::Push && Kind != EKind::Orbit && Kind != EKind::Crane) Over = TEXT("stop");
            else if (WasStill > 1.5 && MovesFor > .25 && MovesFor < 1.5 && Kind != EKind::Low) Over = TEXT("go");
        }
        if (Over && !Why)
        {
            Why = Over;
            if (Outside >= Most) return Home(*PC, Over, Him.bChased ? 2.4 : 4.);
        }
        if (!Why && Rig.Left() < Early && Outside < Most && !Plan.bBegun) Ask(nullptr, Rig.Left());
    }
    // ---- his own view, until there is something better
    else if (!Why)
    {
        if (Clock < Until - Early && !Only.IsValid()) return;
        if (!Plan.bBegun) Ask(StillFor > 1.5 ? TEXT("stop") : nullptr, Until - Clock);
        if (Clock >= Until) Why = Only.IsValid() ? TEXT("asked") : TEXT("own");
    }

    if (Plan.bBegun && !Plan.bReady && Think(Plan, Him, Before, Why ? UrgentRays : Rays) && Plan.Found())
        IStreamingManager::Get().AddViewLocation(Plan.Chosen.bWorld ? Plan.Chosen.From : Him.At, 1.f, false, 1.5f);     // so that its textures are there at the cut
    if (!Why) return;

    // ---- a cut is due
    if (!Plan.bBegun) { Ask(Why, .1); return; }
    if (!Plan.bReady) return;
    if (!Only.IsValid() && !bIdle && CanUse() && !Plan.Worth()) return Home(*PC, TEXT("poor"), bFilms ? 3. : 2.);        // his own view is better than that
    if (CanUse() && CutTo(*PC)) return;
    if (Plan.Found() && Urgent == 0.) { Urgent = Clock; Ask(Why, .1); return; }     // it was a good place a moment ago: once more
    ++Failed;
    UE_LOG(LogPalmDirector, Display, TEXT("PALM_SHOT none tried=%d why=%s in_a_row=%d by=%s"), Plan.Tries.Num(), Plan.Found() ? TEXT("late") : TEXT("blocked"), Failed, Plan.By.IsEmpty() ? TEXT("-") : *Plan.By);
    Before.Misses = Failed;
    if (Only.IsValid() && Failed < 5) { Urgent = 0.; Ask(Why, .1); return; }        // it was asked for: other places for the same picture
    Only = nullptr;
    Home(*PC, TEXT("none"), 2.5);
}

// ---- palm.Shots.Edit: one picture after the other

void UPalmDirector::Tell(const UWorld* World, const FPalmBeat& Beat)
{
    UPalmDirector* const Self = Of(World);
    if (!Self) return;
    if (Beat.Act != Self->Beat.Act) Self->ActedAt = Self->Clock;
    Self->Beat = Beat;
    Self->With = Beat.With;
    Self->ToldFrame = GFrameCounter;
}

void UPalmDirector::Lanterns()
{
    const UWorld* const World = GetWorld();
    const int32 Count = PalmCity::Dark(this) > .2f ? FPalmBeachLook::LampCount(World) : 0;
    if (Count == 0)
    {
        Burning.Reset();
        Counted.Reset();
        LampAt = 0;
        bCounted = false;
        Him.Lamps = nullptr;
        return;
    }
    for (int32 K = 0; K < 48 && LampAt < Count; ++K, ++LampAt)
    {
        FPalmBeachLook::FLampSeen Its;
        if (!FPalmBeachLook::LampAt(World, LampAt, Its) || !Its.Light->IsVisible() || Its.Light->Intensity <= .4f * Its.Own) continue;       // in the dusk they come on one by one
        const FVector P = Its.Light->GetComponentLocation();
        if (FVector::DistSquared2D(P, Him.At) < FMath::Square(14000.)) Counted.Add(P);
    }
    if (LampAt >= Count)
    {
        Swap(Burning, Counted);
        Counted.Reset();
        LampAt = 0;
        bCounted = true;
    }
    Him.Lamps = bCounted ? &Burning : nullptr;
}

const APalmVehicle* UPalmDirector::Boards() const
{
    const APlayerController* const PC = GetWorld()->GetFirstPlayerController();
    const APawn* const Pawn = PC ? PC->GetPawn() : nullptr;
    const bool bAsked = Only.IsValid() && OnlyKind == EKind::Door;
    if (!Pawn || !PalmCut::AtDoors() || (Him.Who != Pawn && !bAsked)) return nullptr;
    if (const APalmVehicle* const Car = Cast<APalmVehicle>(Pawn)) return bAsked || Car->IsBoarding() ? Car : nullptr;
    const AGulfCharacter* const Hero = Cast<AGulfCharacter>(Pawn);
    if (!Hero) return nullptr;
    // While he climbs in a figure of the car's own is to be seen, and he is not.
    if (Hero->IsBoardWalking() || Hero->IsHidden()) for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(GetWorld()))
        if (const APalmVehicle* const Car = Each.Get(); Car && (Car->IsBoardWalkTarget() || (Car->IsBoarding() && Car->GetDriverCharacter() == Hero))) return Car;
    if (!bAsked) return nullptr;
    const APalmVehicle* const Was = Cast<APalmVehicle>(Him.With.Get()), *const Near = Was ? Was : APalmVehicle::FindNearest(Hero, 1500.f);
    return OnWheels(Near) ? Near : nullptr;
}

void UPalmDirector::Knows(bool bBySelf, int32 Stars, float Step)
{
    static const FName Head(TEXT("head"));
    const bool bTold = bBySelf && !Only.IsValid() && GFrameCounter <= ToldFrame + 2;
    const AActor* Its = bTold ? With.Get() : nullptr;
    const APalmVehicle* const Gets = !Its || Beat.bBoards ? Boards() : nullptr;
    if (Gets) Its = Gets;
    FVector Mate = FVector::ZeroVector;
    bool bRolls = false;                    // what lags behind him in a car that drives comes after him in jerks
    if (const APalmVehicle* const Car = Cast<APalmVehicle>(Its))
    {
        bRolls = Gets && FMath::Abs(Car->GetSignedSpeed()) > 30.f;
        Mate = Car->GetActorLocation() + FVector(0., 0., 35.);
        if (Gets || (Beat.bBoards && PalmCut::AtDoors()))
        {
            // The handle until he is on his way to it, and from then on his head.
            double Yaw = 0.;
            const FVector Door = PalmCut::DoorFor(*Car, Him);
            Mate = FVector(Door.X, Door.Y, Him.At.Z - Him.Drop + 118.);
            if (FVector At; Climbs(*Car, At, Yaw)) Mate = At - FVector(0., 0., 24.);
            if (const AGulfCharacter* const Out = Him.bCar && Clock < ThroughAt + 3. ? Cast<AGulfCharacter>(GetWorld()->GetFirstPlayerController()->GetPawn()) : nullptr) Mate = Out->GetActorLocation() + FVector(0., 0., 42.);
        }
    }
    else if (Its)
    {
        // Who plays an instrument may sit, so it goes by the head.
        const ACharacter* const Person = Cast<ACharacter>(Its);
        const USkeletalMeshComponent* const Body = Person ? Person->GetMesh() : nullptr;
        Mate = Body && Body->DoesSocketExist(Head) ? Body->GetSocketLocation(Head) - FVector(0., 0., 28.) : Its->GetActorLocation() + FVector(0., 0., 42.);
    }
    Him.Mate = Its && Him.With == Its && !bRolls && !Him.Mate.IsZero() && (Gets || FVector::DistSquared(Him.Mate, Mate) < 1.e4) ? FMath::Lerp(Him.Mate, Mate, 1. - FMath::Exp(-Step / .35)) : Mate;
    Him.With = Its;
    const bool bIn = Gets && Gets->IsBoarding();
    Him.bBoards = (Its && bTold && Beat.bBoards) || bIn || (Gets && !Him.bCar && FVector::DistSquared2D(Him.At, PalmCut::DoorFor(*Gets, Him)) < FMath::Square(430.));
    // From the hand on the handle until the door is shut or he has both feet on the ground, and a breath more.
    if (bFilms && Rig.Shot().Kind == EKind::Door)
    {
        if (bIn || (Gets && Gets->IsBoardWalkTarget())) Rig.Holds(.9);
        else if (bThrough && !Cast<APalmVehicle>(GetWorld()->GetFirstPlayerController()->GetPawn())) Rig.Ends(.9);
    }
    if (bIn) ThroughAt = Clock;
    if (bIn != bThrough) UE_LOG(LogPalmDirector, Display, TEXT("PALM_SHOT door %s kind=%s age=%.1f named=%d"), bIn ? TEXT("opens") : TEXT("shut"), PalmShots::Name(Rig.Shot().Kind), Rig.Age(), Only.IsValid() ? 1 : 0);
    if (bIn != bThrough && Rig.Shot().Kind == EKind::Door) Rig.Eases();
    if (bIn != bThrough) GetsOut = bIn && Him.bCar ? 1 : 0;
    bThrough = bIn;
    Him.bTalks = Its && bTold && Beat.bTalks && !Him.bBoards && FVector::DistSquared2D(Him.At, Mate) < FMath::Square(900.);
    Him.bLooks = bTold && Beat.bLooks;
    // It rises at once and goes down slowly, too, while he keeps still in some corner, nobody shoots, and he waits until they have gone by.
    const bool bWaits = Him.bChased && !Him.bCar && StillFor > 2. && PalmCity::QuietFor(this) > 6.;
    const float Now = Only.IsValid() ? 0.f : PalmCut::Tension(*GetWorld(), Him, Stars) * (bWaits ? .5f : 1.f);
    Tense = Now > Tense ? Now : float(Now + (Tense - Now) * FMath::Exp(-Step / 5.));
    Him.Tense = Tense;
    if (!Him.bChased) Chaser = nullptr;
    else if (Clock > ChaserAt + .5)
    {
        ChaserAt = Clock;
        Chaser = Hunter();
    }
    Him.Hunter = Chaser.IsValid() ? Chaser->GetActorLocation() : FVector::ZeroVector;
}

const AActor* UPalmDirector::Hunter() const
{
    const AActor* Best = nullptr;
    double Least = FMath::Square(9000.);
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(GetWorld()))
    {
        const APalmVehicle* const Car = Each.Get();
        const double Away = Car ? FVector::DistSquared2D(Car->GetActorLocation(), Him.At) : UE_BIG_NUMBER;
        if (Away < Least && Him.Who != Car && !Car->IsHidden() && (Car->GetSpeedKmh() > 8.f || Away < FMath::Square(3000.)) && IsPatrol(*Car)) { Least = Away; Best = Car; }
    }
    for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(GetWorld()))
    {
        const APalmPed* const Ped = Cast<APalmPed>(Each.Get());
        const double Away = Ped && Ped->IsOfficer() && Ped->IsAvailable() && !Ped->IsHidden() ? FVector::DistSquared2D(Ped->GetActorLocation(), Him.At) * 4. : UE_BIG_NUMBER;       // one man is not as much to look at as a car
        if (Away < Least) { Least = Away; Best = Ped; }
    }
    return Best;
}

void UPalmDirector::Outgoing(const APlayerController& PC, double Lead)
{
    const FVector Eye = bFilms ? ShownAt : PC.PlayerCameraManager ? PC.PlayerCameraManager->GetCameraLocation() : Him.At;
    const FVector Heart = Him.Heart() + (bFilms && Rig.Shot().bWorld ? Him.Soon(Lead) - Him.At : FVector::ZeroVector);        // he goes by one that stands
    const bool bMate = bFilms && Rig.Shot().Mix > .75f && !Him.Mate.IsZero();
    Before.From = (Eye - (bMate ? Him.Mate : Heart)).GetSafeNormal();
    Before.Flow = PalmCut::FlowOf(Him, Eye, Heart);
}

void UPalmDirector::AskNext(const APlayerController& PC, const TCHAR* Reason, double Lead, PalmCut::EScene Now)
{
    if (const AActor* const Who = Him.Who.Get(); Who && Him.bCar)
    {
        FHitResult Floor;
        const FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmDirector), false, Who);
        if (GetWorld()->LineTraceSingleByObjectType(Floor, Him.At, Him.At - FVector(0., 0., 300.), FCollisionObjectQueryParams(ECC_WorldStatic), Query)) Him.Drop = Him.At.Z - Floor.ImpactPoint.Z;
    }
    else if (const ACharacter* const Person = PalmShots::Beats() ? Cast<ACharacter>(Him.Who.Get()) : nullptr)
    {
        // On his heels he is nearer to the ground, and so is his face.
        static const FName Head(TEXT("head"));
        Him.Drop = Person->GetSimpleCollisionHalfHeight();
        const USkeletalMeshComponent* const Body = Person->GetMesh();
        Him.Head = Body && Body->DoesSocketExist(Head) ? FMath::Clamp(Body->GetSocketLocation(Head).Z - Him.At.Z, 10., 90.) : Him.Drop * .7;
    }
    const double Soon = FMath::Clamp(Lead, 0., EditEarly);
    Light(Soon);
    if (Now != Scene || Him.With != Met)
    {
        Scene = Now;
        Met = Him.With;
        Before.Place = 0;
        Before.Hand = 0.;
    }
    Outgoing(PC, Soon);
    Before.Wish = Only.IsValid() ? OnlySide : 0.;
    if (Only.IsValid() && OnlySide == 0. && OnlyKind == EKind::Side && bFilms && FMath::Abs(Before.Flow) > .25 && PalmCarRig::Has(Him)) Before.Wish = FMath::Sign(Before.Flow);       // something came between: from the other side he would drive the other way at once
    Before.Left = !Only.IsValid() ? 0. : OnlyEnds > 0. ? OnlyEnds - Clock : double(OnlySeconds);
    PalmCut::Offer(Plan, Him, Before, Scene, Reason, Soon, Only.IsValid() ? OnlyKind : EKind::Count);
    for (FShot& Each : Plan.Tries)
    {
        if (Only.IsValid()) { if (Before.Left > 0.) Each.Seconds = float(Before.Left); }
        else if (bIdle) Each.Seconds *= 1.5f;           // nobody is in a hurry
        else if (bRides && (Each.bWorld || Each.Car == PalmCarRig::EMove::Front)) Each.Seconds = FMath::Min(Each.Seconds, Each.Car == PalmCarRig::EMove::Pass ? 4.4f : 3.f);        // who steers wants to see where he goes
    }
    Plan.bHurry = Reason != nullptr;
    Plan.Made = Clock;
}

bool UPalmDirector::Meets()
{
    Him.Meets = FVector::ZeroVector;
    const APalmVehicle* const Ride = Him.bCar ? Cast<APalmVehicle>(Him.Who.Get()) : nullptr;
    const UPrimitiveComponent* const Hull = Ride ? Cast<UPrimitiveComponent>(Ride->GetRootComponent()) : nullptr;
    const double Speed = Him.Going.Size2D();
    if (!Hull || Speed < 850. || !OnWheels(Ride) || CVarAhead.GetValueOnGameThread() == 0) return false;
    constexpr double Most = .62;
    const FVector Go = Him.Soon(Most) - Him.At, Way = Go.GetSafeNormal2D(), From = Him.At + FVector(0., 0., 10.), To = From + Way * (Go.Size2D() + Him.Half.X) + FVector(0., 0., Go.Z);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmDirector), false, Ride);
    Query.AddIgnoredActor(Ride->GetDriverCharacter());
    FHitResult Hit;
    // Two thirds as broad as he is: what he only scrapes along does not stop him, nor does a slope or a kerb.
    if (!GetWorld()->SweepSingleByChannel(Hit, From, To, Way.ToOrientationQuat(), Hull->GetCollisionObjectType(), FCollisionShape::MakeBox(FVector(12., Him.Half.Y * .62, 26.)), Query)) return false;
    if (Hit.bStartPenetrating || (Hit.ImpactNormal | Way) > -.55 || Cast<ACharacter>(Hit.GetActor()) || (Hit.GetComponent() && Hit.GetComponent()->IsSimulatingPhysics())) return false;
    const APalmVehicle* const Other = Cast<APalmVehicle>(Hit.GetActor());
    const double Closes = Speed - (Other ? (Other->GetActorForwardVector() * Other->GetSignedSpeed()) | Way : 0.), Room = FMath::Max(0., Hit.Distance + 12. - Him.Half.X);
    if (Closes < 800. || Room > Closes * Most || Room > Closes * Closes / 2100.) return false;          // the last: he can still stop
    const double In = Room / Closes;
    Him.Meets = Him.At + Way * (Speed * In + Him.Half.X);
    MeetsAt = Clock;
    UE_LOG(LogPalmDirector, Display, TEXT("PALM_SHOT meets in=%.2f kmh=%.0f closes=%.0f what=%s runs=%s"), In, Speed * .036, Closes * .036, Other ? TEXT("car") : TEXT("place"), PalmShots::Name(Rig.Shot().Kind));
    return true;
}

const TCHAR* UPalmDirector::Changes(PalmCut::EScene Now, float Step)
{
    using PalmCut::EScene;
    NewFor = Now != Scene || (Now == EScene::Talks && Him.With != Met) ? NewFor + Step : 0.;
    if (Clock < KeptAt + 1.6) return nullptr;           // there was nothing better a moment ago
    if (Scene == EScene::Boards && Now != EScene::Boards && Clock < ThroughAt + .9) return nullptr;       // he is just out of it, or just in
    const double Shortest = PalmShots::Beats() ? 1.4 : 1.1, Age = Rig.Age(), Least = FMath::Max(Shortest, FMath::Lerp(2.4, 1.1, double(Tense)));
    const bool bClose = Now == EScene::Talks || Now == EScene::Boards;
    if (NewFor > (Now == EScene::Walks ? .35 : .12) && Age > (bClose ? Shortest : Least) && (PalmShots::Beats() || !(Scene == EScene::Boards && Now == EScene::Drives && MovesFor < 1.4 && NewFor < 5.)))        // who has just sat down is seen to drive off: from where he got in, or from a wheel
        switch (Now)
        {
        case EScene::Walks: return TEXT("go");
        case EScene::Stands: return TEXT("stop");
        case EScene::Drives: return TEXT("drive");
        case EScene::Chased: return TEXT("chase");
        case EScene::Boards: return TEXT("door");
        case EScene::Talks: return TEXT("talk");
        default: break;
        }
    const double Speed = Him.Going.Size2D();
    // Somebody is in his way: from behind there is nothing more to be seen than the back of his car.
    if (PalmCut::Stuck(Him, StillFor) && Age > 1.6)
        if (const FShot& Runs = Rig.Shot(); Runs.Kind == EKind::Trail || Runs.Car == PalmCarRig::EMove::Side || (Runs.Kind == EKind::Crane && Age > 3.)) return TEXT("stop");
    if (Him.bCar && Rig.Shot().bWorld && FMath::Abs(Him.Turning) > 25. && Speed > 400. && Age > Least) return TEXT("turn");
    if (const APalmVehicle* const Ride = Speed > 400. && Age > FMath::Max(Least, 1.6) && PalmCarRig::Has(Him) ? Cast<APalmVehicle>(Him.Who.Get()) : nullptr)
    {
        // The next picture is there before the bend is: his front wheels tell of it, and the line he follows when he plays by himself. A lens far beside him would look into a wall.
        const bool bFar = Rig.Shot().Car == PalmCarRig::EMove::Side || (Rig.Shot().bWorld && Rig.Shot().Car != PalmCarRig::EMove::Pass);
        const UPalmAuto* const Plays = bFar && Asked.IsValid() ? UPalmAuto::Of(GetWorld()) : nullptr;
        if (bFar && (FMath::Abs(FPalmCarStance::Of(*Ride).SteerRate) > 27.f || (Plays && FMath::Abs(Plays->Bends(Speed * .3, Speed * 1.5)) > 38.))) return TEXT("turn");
    }
    if (Clock > ActedAt + .25 && Clock < ActedAt + .7 && Age > Least + .6) return TEXT("act");
    return nullptr;
}

// What has just begun is seen to its end; then his face, or the front of his car; and then the whole place.
void UPalmDirector::Reacts(const FPalmEvent& What, const FVector& At)
{
    if (!PalmCut::IsOn() || !bFilms || bMoment || Only.IsValid() || Rig.Shot().bStays || What.Kind == EPalmEvent::Lightning || Clock < ReactedAt + 8.) return;
    if (FVector::DistSquared2D(What.Where, At) > FMath::Square(What.Kind == EPalmEvent::Shot || What.Kind == EPalmEvent::Thrown ? 3500. : 6000.)) return;
    ReactedAt = Clock;
    Rig.Ends(FMath::Max(1.3, 2. - Rig.Age()));
    Before.bReacts = true;
    Plan = FPlan();
    Why = nullptr;
}

void UPalmDirector::Counts(const FVector& At)
{
    const int32 Size = PalmCut::SizeOf(Plan.Chosen, Him);
    const APlayerController* const PC = GetWorld()->GetFirstPlayerController();
    if (PC) Outgoing(*PC, 0.);
    const bool bMate = Plan.Chosen.Mix > .75f && !Him.Mate.IsZero(), bSameOne = !bFilms || FMath::Abs(Plan.Chosen.Mix - LastMix) < .3f;
    const FVector Heart = Him.Heart(), From = (At - (bMate ? Him.Mate : Heart)).GetSafeNormal();
    const double Flow = PalmCut::FlowOf(Him, At, Heart), Near = FMath::Clamp(FVector::DotProduct(From, Before.From), -1., 1.);
    const bool bCrossed = FMath::Min(FMath::Abs(Before.Flow), FMath::Abs(Flow)) > .25 && Before.Flow * Flow < 0.;
    const bool bAlike = Size == Before.Size && Size == Before.SizeBefore, bJump = bSameOne && Near > .866 && Before.Size != INDEX_NONE && FMath::Abs(Size - Before.Size) < 2;
    Lit = PalmCut::Lights(Plan.Chosen, Him, Him.At, Him.Yaw);
    Tally.Cut(bCrossed, bAlike, bJump, Why);
    if (bFilms) { Tally.Hidden += Rig.Hidden(); Tally.Crowded += Rig.Crowded(); }
    UE_LOG(LogPalmDirector, Display, TEXT("PALM_CUT cut kind=%s size=%d was=%d scene=%s tense=%.2f s=%.1f why=%s after=%.1f hidden=%.1f near=%.1f turn=%.0f flow=%.2f was_flow=%.2f crossed=%d alike=%d jump=%d wants=%d lit=%.2f hunter_m=%.0f shown=%.1f tried=%d edit=%d"),
        PalmShots::Name(Plan.Chosen.Kind), Size, Before.Size, PalmCut::Name(Scene), Tense, Plan.Chosen.Seconds, Why ? Why : TEXT("-"), bFilms ? Rig.Age() : 0., bFilms ? Rig.Hidden() : 0., bFilms ? Rig.Crowded() : 0.,
        FMath::RadiansToDegrees(FMath::Acos(Near)), Flow, Before.Flow, bCrossed ? 1 : 0, bAlike ? 1 : 0, bJump ? 1 : 0, Plan.Wants, Lit, Him.Hunter.IsZero() ? 0. : FVector::Dist2D(Him.Hunter, Him.At) * .01, Plan.Chosen.Tells, Plan.At, PalmCut::IsOn() ? 1 : 0);
    if (Plan.Chosen.Kind == EKind::Both || Plan.Chosen.Kind == EKind::Over || Plan.Chosen.Kind == EKind::Alone) Before.Hand = Flow >= 0. ? 1. : -1.;
    Before.SizeBefore = Before.Size;
    Before.Size = Size;
    Before.From = From;
    Before.Flow = Flow;
    Before.bReacts = false;
    Before.Backs = !bMate && FVector::DotProduct(From.GetSafeNormal2D(), Him.Faces()) < -.3 ? Before.Backs + 1 : 0;
    if (Him.bCar || (!Him.bChased && !Only.IsValid())) Before.Runs = Before.Feet = 0;
    else { ++Before.Runs; Before.Feet += Plan.Chosen.Kind == EKind::Low; }
    ++Before.Place;
    if (Size >= 4) Before.Whole = 0.;
    LastMix = Plan.Chosen.Mix;
}

bool UPalmDirector::Flips(const APlayerController& PC)
{
    if (!Him.bCar || !PalmShots::IsHeavy() || !Plan.Found()) return false;
    Outgoing(PC, 0.);
    const double Flow = PalmCut::FlowOf(Plan.Chosen, Him);
    if (Before.Flow * Flow > 0. || FMath::Min(FMath::Abs(Before.Flow), FMath::Abs(Flow)) < .25) return false;
    if (FlipsAt < 0.) UE_LOG(LogPalmDirector, Display, TEXT("PALM_SHOT waits why=bend kind=%s flow=%.2f next=%.2f"), PalmShots::Name(Plan.Chosen.Kind), Before.Flow, Flow);
    return true;
}

void UPalmDirector::Edit(APlayerController& PC, float Step)
{
    using PalmCut::EScene;
    const bool bOnly = Only.IsValid();
    const EScene Now = PalmCut::SceneOf(Him, StillFor);
    const bool bBeats = PalmShots::Beats();
    const APalmVehicle* const Ride = Him.bCar ? Cast<APalmVehicle>(Him.Who.Get()) : nullptr;
    bool bNose = false;                     // it has just run into something, hard, with its nose
    if (Ride)
    {
        const FPalmCarStance Its = FPalmCarStance::Of(*Ride);
        if (const double Since = GetWorld()->GetTimeSeconds() - Its.BlowAt; Its.Blows != Blows && Its.BlowKmh > 26.f && Since < 4.) { HitAt = Clock - Since; bNose = Its.bBlowNose && Since < .2; }
        Blows = Its.Blows;
    }
    if (!Ride || MovesFor > 1.2) Him.bWrecked = false;
    else if (HitAt > 0. && Clock > HitAt + .4 && Him.Going.Size2D() < 140.) Him.bWrecked = true;
    if (!Ride || Clock > HitAt + 6.) HitAt = -1.;
    if (bThrough) bFresh = true;
    else if (!Ride || MovesFor > 2.6 || Clock > ThroughAt + 14.) bFresh = false;
    Him.bSetsOff = bFresh && !bThrough;
    if (Him.bCar || MovesFor > .5) bHid = false;
    Him.bHides = bHid;
    Before.Whole = bFilms && Before.Size >= 4 ? 0. : Before.Whole + Step;

    if (bFilms && bOnlyDue && Twin.IsValid())       // the one that was asked for is not there yet
    {
        FVector At = FVector::ZeroVector;
        FRotator Way = FRotator::ZeroRotator;
        float Fov = 50.f;
        Rig.Tick(Him, Step, At, Way, Fov);
        Show(At, Way, Fov, false);
    }
    // ---- the picture that runs
    if (bFilms && !bOnlyDue)
    {
        FVector At = FVector::ZeroVector;
        FRotator Way = FRotator::ZeroRotator;
        float Fov = 50.f;
        const FVector Was = ShownAt;
        const TCHAR* Over = Rig.Tick(Him, Step, At, Way, Fov);
        Show(At, Way, Fov, false);
        // The body of another car is round the lens, or will be in the next frame, or he has just run his nose into something and the lens was before it: dark, or a blur, until that is noticed
        // and another place is found. So there is another picture in this very frame, also instead of one that was asked for by name: the blow from beside that place, or from behind him.
        if (bBeats && Ride && !Ride->IsBoarding() && !IsWhy(Why, TEXT("swallowed")))
        {
            const FVector Nose = FRotator(0., Him.Yaw, 0.).Vector(), Off = At - Him.At, Moved = At - Was;
            const bool bBefore = bNose && !Rig.Shot().bWorld && FMath::IsWithin(Off | Nose, Him.Half.X, Him.Half.X + 800.) && FMath::Abs(Off.Y * Nose.X - Off.X * Nose.Y) < Him.Half.Y + 150.;
            const APalmVehicle* const Other = Swallows(*Ride, At, Moved.SizeSquared() < FMath::Square(400.) ? Moved : FVector::ZeroVector, GetWorld()->GetDeltaSeconds(), -5.);
            if (Other || bBefore)
            {
                // Is that the one he runs into? So much room is left before his nose.
                const FVector Goes = bBefore ? Nose : Him.Faces();
                const double Wide = Him.Half.Y * .8, Speed = Him.Going.Size2D(), Closes = Other ? FMath::Max(1., Speed - Other->GetSignedSpeed() * (Other->GetActorForwardVector() | Goes)) : 1.;
                double Room = 0.;
                while (!bBefore && Room < 500. && !Enters(*Other, Him.At + Goes * (Him.Half.X - Wide + Room), FVector::ZeroVector, 0., Wide)) Room += 25.;
                const bool bHits = bBefore || Room < FMath::Min(500., Closes * .45);
                UE_LOG(LogPalmDirector, Display, TEXT("PALM_SHOT swallowed kind=%s by=%s blow=%d hits_in=%.2f kmh=%.0f m=%.1f age=%.1f named=%d"), PalmShots::Name(Rig.Shot().Kind),
                    Other ? *Other->GetName() : TEXT("-"), bBefore ? 1 : 0, bHits ? Room / Closes : -1., Speed * .036, Off.Size() * .01, Rig.Age(), bOnly ? 1 : 0);
                if (!bOnly || bHits || OnlyEnds - Clock < 1.2)          // or else the same from another place, for what is left of the time
                {
                    Only = nullptr;
                    if (bOnly && (!Twin.IsValid() || Ride != PC.GetPawn())) return Home(PC, TEXT("swallowed"), 3.);      // his own view, or the one from behind him that is always there
                }
                if (bHits) Him.Meets = Him.At + Goes * (Speed * Room / Closes + Him.Half.X);
                Why = TEXT("swallowed");
                Failed = 0;
                AskNext(PC, bHits ? TEXT("crash") : Why, 0., Now);
                const auto Dark = [&](const FShot& Shot)
                {
                    const FVector P = Shot.bWorld ? Shot.From : Him.At + FRotator(0., Him.Yaw, 0.).RotateVector(Shot.From);
                    return Swallows(*Ride, P, Shot.bWorld ? FVector::ZeroVector : Him.Going * .4, .4, 15.) != nullptr;
                };
                const auto Takes = [&]
                {
                    if (!CutTo(PC)) return false;
                    if (bHits) MeetsAt = Clock;                                 // no other picture of the same blow
                    if (bDue && Moment.Kind == EPalmEvent::Crash) { bDue = false; LastMoment = Clock; }
                    return true;
                };
                Plan.Tries.RemoveAll(Dark);
                Think(Plan, Him, Before, 600);
                if (Plan.Found() && Takes()) return;
                if (Plan.SpareIs > -50.f)
                {
                    Plan.Chosen = Plan.Spare;
                    Plan.Best = Plan.SpareIs;
                    if (Takes()) return;
                }
                Plan.Chosen = PalmCut::Trail(Him);
                Plan.Best = 0.f;
                for (int32 Hand = 0; Hand < 2; ++Hand)
                {
                    if (!Dark(Plan.Chosen) && Takes()) return;
                    Plan.Chosen.From.Y *= -1.;
                    Plan.Chosen.To.Y *= -1.;
                }
                return AskNext(PC, Why, .05, Now);                              // no room anywhere: the first there is, as after any other picture that is spoilt
            }
        }
        if (bOnly)
        {
            if (!Over && !Why) return;
            if (!Why && Twin.IsValid() && (!Spoilt(Over) || IsWhy(Over, TEXT("left")) || OnlyEnds - Clock < 1.2))        // it has had its time: the director goes on from here
            {
                Only = nullptr;
                Why = Over;
                Failed = 0;
                return AskNext(PC, Why, .05, Now);
            }
            if (!Why && (Rig.Shot().Car == PalmCarRig::EMove::None || !Spoilt(Over) || IsWhy(Over, TEXT("gone")) || OnlyEnds - Clock < 1.2))
            {
                Only = nullptr;
                return Home(PC, Over, 3.);
            }
            if (!Why) { Why = Over; Failed = 0; }       // something has come between, or he has gone by: the same from another place, for what is left of the time
        }
        else
        {
            // Whoever gets out is seen to do so. From a wheel, or over the roof from the other side, he is not, and that picture is over at once, however short it was; one that shows the door
            // goes on until he is out.
            if (bBeats && GetsOut == 1 && Ride)
            {
                GetsOut = ShowsDoor(*Ride, Him, Rig.Shot().Kind, At, Way, Fov) ? 2 : 3;
                UE_LOG(LogPalmDirector, Display, TEXT("PALM_SHOT out kind=%s age=%.1f shows=%d"), PalmShots::Name(Rig.Shot().Kind), Rig.Age(), GetsOut == 2 ? 1 : 0);
                Why = nullptr;
                Plan = FPlan();
                Failed = 0;
                if (GetsOut == 2) Rig.Holds(1.6);
                else
                {
                    Why = TEXT("out");
                    return AskNext(PC, Why, .05, Now);
                }
            }
            // He has got away from them, sits down in some corner and holds his breath: his face, and that picture stays for as long as he does.
            const bool bStays = Rig.Shot().bStays, bCovered = bStays && IsWhy(Over, TEXT("hidden")) && Rig.Age() > 2.5;
            AwayFor = bStays && FVector::DotProduct(FRotator(0., Him.Yaw, 0.).Vector(), (At - Him.At).GetSafeNormal2D()) < -.1 ? AwayFor + Step : 0.;
            if (bStays && bHid && Rig.Age() > 2.5 && PalmCity::QuietFor(this) < .4) Him.bHides = bHid = false;        // they have found him
            if (bStays && bHid && !Why && AwayFor < 1. && !bCovered && !IsWhy(Over, TEXT("time")) && !IsWhy(Over, TEXT("gone"))) return;
            if (bStays && !bHid && !Over && Rig.Age() > 1.4) Over = TEXT("go");
            const ACharacter* const Person = bBeats && Him.bChased && !Him.bCar && Now == EScene::Chased && !IsWhy(Why, TEXT("hides")) && (!bHid || AwayFor >= 1. || bCovered) ? Cast<ACharacter>(Him.Who.Get()) : nullptr;
            if (Person && Person->bIsCrouched && Him.Going.Size2D() < 200. && (Why || Over || Rig.Age() > 1.4) && PalmCity::QuietFor(this) > 1.5)
            {
                if (StillFor > .3 && (FMath::Abs(Him.Turning) < 25. || StillFor > 1.2))
                {
                    Him.bHides = bHid = true;
                    AwayFor = 0.;
                    Why = TEXT("hides");
                    Failed = 0;
                    return AskNext(PC, Why, .05, Now);
                }
                if (!Spoilt(Over) && !Spoilt(Why) && (StillFor > .05 || Rig.Age() < 4.5))        // he goes down, and turns round to where they will come from: no other picture for that second
                {
                    Why = nullptr;
                    Plan = FPlan();
                    return;
                }
            }
            // He has got by after all, or backs away from it: that camera looks at the place, and not after him.
            if (!Over && Rig.Shot().Kind == EKind::Path && Rig.Age() > .7 && Him.Going.Size2D() > 300. && FVector::DistSquared2D(Him.At, Him.Meets) > FMath::Square(Him.Half.X + 500.)) Over = TEXT("passed");
            // The blow is seen from beside it, and by a camera that is there before he is.
            if (!IsWhy(Why, TEXT("crash")) && Clock > MeetsAt + 4. && Meets())
            {
                if (Rig.Shot().Car == PalmCarRig::EMove::Side && Rig.Age() > .3) Rig.Holds(2.);         // it is already
                else
                {
                    Why = TEXT("crash");
                    Failed = 0;
                    return AskNext(PC, Why, .05, Now);
                }
            }
            // It stands there now: what the blow has done, once the picture of the blow itself has been seen.
            if (bBeats && (!Why || IsWhy(Why, TEXT("after"))) && HitAt > 0. && Clock > HitAt + .9 && Ride && !Ride->IsBoarding() && Him.Going.Size2D() < 140.)
            {
                HitAt = -1.;
                Why = TEXT("wreck");
                Failed = 0;
                return AskNext(PC, Why, .05, Now);
            }
            if (Over && Spoilt(Over) && Rig.Age() < (bBeats ? 1.4 : .8) && !IsWhy(Over, TEXT("gone")) && !IsWhy(Over, TEXT("left"))) Over = nullptr;       // two cuts in half a second are worse than a mast
            if (IsWhy(Over, TEXT("time")) && Before.bReacts) Over = TEXT("react");
            if (!Over && GetsOut != 2) Over = Changes(Now, Step);
            // He is on his feet and they are after him: which way he runs is known in a moment, and only then is there a picture of it.
            if (bBeats && !Why && (IsWhy(Over, TEXT("time")) || IsWhy(Over, TEXT("react")) || IsWhy(Over, TEXT("chase"))) && Now == EScene::Chased && !Him.bCar && Before.Runs == 0
                && (Him.Going.Size2D() < 240. || FMath::Abs(Him.Turning) > 140.) && (Rig.Age() < 4.5 || Clock < ThroughAt + 2.5))
            {
                Plan = FPlan();
                return;
            }
            if (Over && !Why) Why = Over;
            if (!Why && !Plan.bBegun && Rig.Left() < EditEarly) AskNext(PC, nullptr, Rig.Left(), Now);
        }
    }
    // ---- his own view, before the first
    else if (!Why)
    {
        if (Clock < Until - EditEarly && !bOnly) return;
        if (!Plan.bBegun) AskNext(PC, nullptr, Until - Clock, Now);
        if (Clock >= Until) Why = bOnly ? TEXT("asked") : TEXT("own");
    }

    if (Plan.bBegun && !Plan.bReady && Think(Plan, Him, Before, Why ? EditUrgent : EditRays) && Plan.Found())
        IStreamingManager::Get().AddViewLocation(Plan.Chosen.bWorld ? Plan.Chosen.From : Him.At, 1.f, false, 1.5f);     // so that its textures are there at the cut
    if (!Why) return;

    // ---- a cut is due
    if (!Plan.bBegun || (!bOnly && Now != Scene && Clock > Plan.Made + .4)) return AskNext(PC, Why, .05, Now);
    if (!Plan.bReady) return;
    if (IsWhy(Why, TEXT("crash")) && bFilms && !bOnly && (!CanUse() || !CutTo(PC)))         // no room beside that place, or no time any more: what runs feels the blow as well
    {
        UE_LOG(LogPalmDirector, Display, TEXT("PALM_SHOT none tried=%d why=crash by=%s"), Plan.Tries.Num(), Plan.By.IsEmpty() ? TEXT("-") : *Plan.By);
        Why = nullptr;
        Plan = FPlan();
        MeetsAt = Clock - 2.;               // and what comes when it has happened may come
        return;
    }
    if (!Why) return;
    const bool bWreck = IsWhy(Why, TEXT("wreck")) || IsWhy(Why, TEXT("hides")) || IsWhy(Why, TEXT("out"));
    if (bWreck && !Plan.Found() && !IsWhy(Why, TEXT("out")))           // whoever gets out is seen at least from behind his car
    {
        UE_LOG(LogPalmDirector, Display, TEXT("PALM_SHOT none tried=%d why=%s by=%s"), Plan.Tries.Num(), Why, Plan.By.IsEmpty() ? TEXT("-") : *Plan.By);
        if (IsWhy(Why, TEXT("hides")) && !Rig.Shot().bStays) { bHid = false; StillFor = 0.; }          // and once more in a moment
        Why = nullptr;
        Plan = FPlan();
        return;
    }
    const bool bSpoilt = Spoilt(Why) || bWreck;         // nothing that waits for a better moment
    if (bFilms && !bOnly && !bSpoilt && Plan.Best < 3.f && Rig.Shot().Kind != EKind::Path && Rig.Age() < 15.)       // what runs is better than anything there is: it goes on for a while
    {
        Rig.Holds(1.6);
        KeptAt = Clock;
        Why = nullptr;
        Plan = FPlan();
        return;
    }
    // The next picture was chosen a second and a half ago. In a bend that has begun since then he would all at once go the other way: this one goes on until he is out of the bend, or until
    // there is one that goes with it.
    if (bFilms && !bOnly && !bSpoilt && !IsWhy(Why, TEXT("react")) && Flips(PC))
    {
        if (FlipsAt < 0.) FlipsAt = FlipsAsked = Clock;
        if (Clock < FlipsAsked + .3) return;
        FlipsAsked = Clock;
        if (Clock < FlipsAt + 1.8) return AskNext(PC, Why, .05, Now);
    }
    FlipsAt = -1.;
    for (int32 Pick = 0; Pick < 2; ++Pick)
    {
        if (Pick)
        {
            if (Plan.SpareIs < -50.f) break;
            Plan.Chosen = Plan.Spare;                   // the one that was kept ready
            Plan.Best = Plan.SpareIs;
        }
        if (Plan.Found() && CanUse() && CutTo(PC)) return;
    }
    if (Plan.Found() && Urgent == 0.) { Urgent = Clock; return AskNext(PC, Why, .05, Now); }       // it was a good place a moment ago: once more
    if (IsWhy(Why, TEXT("hides")) && bFilms && !bOnly)          // better what runs than his back
    {
        if (!Rig.Shot().bStays) { bHid = false; StillFor = 0.; }
        Why = nullptr;
        Plan = FPlan();
        Urgent = 0.;
        return;
    }
    const int32 Misses = ++Failed;
    UE_LOG(LogPalmDirector, Display, TEXT("PALM_SHOT none tried=%d why=%s in_a_row=%d by=%s"), Plan.Tries.Num(), Plan.Found() ? TEXT("late") : TEXT("blocked"), Failed, Plan.By.IsEmpty() ? TEXT("-") : *Plan.By);
    Before.Misses = Misses;
    if (bOnly)
    {
        const bool bKeeps = OnlySide == 0. && Before.Wish != 0.;
        const bool bOurs = OnlyKind == EKind::Low || OnlyKind == EKind::Side || OnlyKind == EKind::Trail || OnlyKind == EKind::Nose || OnlyKind == EKind::Tele;       // a crane or a drone that was asked for stays one
        if (Failed == (bKeeps ? 1 : 3) && bOurs && PalmCarRig::Has(Him)) { OnlyKind = OnlyKind == EKind::Trail ? EKind::Low : EKind::Trail; OnlySide = bKeeps ? Before.Wish : 0.; }       // no room for that one here: behind him there is
        if (Failed < 5) { Urgent = 0.; return AskNext(PC, Why, .05, Now); }        // it was asked for: other places for the same picture
        Only = nullptr;
        return Home(PC, TEXT("none"), 2.5);
    }
    // There is always room behind him.
    Plan.Chosen = PalmCut::Trail(Him);
    Plan.Best = 0.f;
    if (CutTo(PC)) { Failed = Before.Misses = Misses; return; }
    Home(PC, TEXT("none"), 1.);
}

static FAutoConsoleCommandWithWorldAndArgs GPalmShotsTry(TEXT("palm.Shots.Try"),
    TEXT("palm.Shots.Try kerb|tele|low|nose|crane|shoulder|push|orbit|drone|mount|wide|side|trail|door [hero|car|police|ped] [seconds]: one picture by itself, of him, of the nearest car that drives, police car or walker"),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World)
    {
        UPalmDirector* const Self = UPalmDirector::Of(World);
        const bool bDone = Self && A.Num() && Self->Try(PalmShots::Named(A[0]), A.Num() > 1 ? A[1] : FString(TEXT("hero")), A.Num() > 2 ? FCString::Atof(*A[2]) : 0.f);
        if (!bDone) UE_LOG(LogPalmDirector, Display, TEXT("PALM_SHOT none tried=0 why=nobody"));
    }));

static FAutoConsoleCommandWithWorldAndArgs GPalmShotsCar(TEXT("palm.Shots.Car"),
    TEXT("palm.Shots.Car low|tail|side|front|pass [seconds] [left|right] [hero|car|police]: one of the cameras for cars, for so long. By its front wheel, low behind it, far beside it with a long lens, before its nose, from the kerb as it goes by"),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World)
    {
        static constexpr EKind Kinds[] = {EKind::Count, EKind::Low, EKind::Trail, EKind::Side, EKind::Nose, EKind::Tele};
        static_assert(UE_ARRAY_COUNT(Kinds) == int32(PalmCarRig::EMove::Count));
        FString Who(TEXT("hero"));
        float Seconds = 0.f;
        double Side = 0.;
        for (int32 I = 1; I < A.Num(); ++I)
        {
            if (A[I].IsNumeric()) Seconds = FMath::Clamp(FCString::Atof(*A[I]), .5f, 120.f);
            else if (A[I] == TEXT("left") || A[I] == TEXT("right")) Side = A[I] == TEXT("right") ? 1. : -1.;
            else Who = A[I];
        }
        UPalmDirector* const Self = UPalmDirector::Of(World);
        const EKind Kind = A.Num() ? Kinds[int32(PalmCarRig::Named(A[0]))] : EKind::Count;
        if (!Self || !Self->Try(Kind, Who, Seconds, Side)) UE_LOG(LogPalmDirector, Display, TEXT("PALM_SHOT none tried=0 why=nobody"));
    }));

static FAutoConsoleCommandWithWorldAndArgs GPalmShotsPath(TEXT("palm.Shots.Path"),
    TEXT("palm.Shots.Path seconds from=X,Y,Z [to=X,Y,Z] look=X,Y,Z|hero|car|police|ped [look2=X,Y,Z] [fov=54-48] [blur=0.004] [hand=0.3] [rest=1]: the camera goes a way of its own. rest: seconds it stands first"),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World)
    {
        FShot Shot;
        Shot.Kind = EKind::Path;
        Shot.bWorld = true;
        Shot.Seconds = A.Num() ? FMath::Clamp(FCString::Atof(*A[0]), .5f, 120.f) : 0.f;
        FString Who(TEXT("hero"));
        bool bFrom = false, bTo = false, bLook = false, bLook2 = false, bWell = A.Num() > 2;
        const auto Place = [](const FString& Text, FVector& Out)
        {
            TArray<FString> Parts;
            if (Text.ParseIntoArray(Parts, TEXT(",")) != 3) return false;
            Out = FVector(FCString::Atod(*Parts[0]), FCString::Atod(*Parts[1]), FCString::Atod(*Parts[2]));
            return true;
        };
        for (int32 I = 1; I < A.Num(); ++I)
        {
            FString Key, Text;
            if (!A[I].Split(TEXT("="), &Key, &Text)) { bWell = false; continue; }
            if (Key == TEXT("from")) bWell &= bFrom = Place(Text, Shot.From);
            else if (Key == TEXT("to")) bWell &= bTo = Place(Text, Shot.To);
            else if (Key == TEXT("look2")) bWell &= bLook2 = Place(Text, Shot.LookTo);
            else if (Key == TEXT("look"))
            {
                bLook = true;
                if (!Place(Text, Shot.LookFrom)) { Shot.bWatches = true; Who = Text; }
            }
            else if (Key == TEXT("fov"))
            {
                FString First, Then;
                if (!Text.Split(TEXT("-"), &First, &Then)) First = Then = Text;
                Shot.FovFrom = FMath::Clamp(FCString::Atof(*First), 5.f, 120.f);
                Shot.FovTo = FMath::Clamp(FCString::Atof(*Then), 5.f, 120.f);
            }
            else if (Key == TEXT("blur")) Shot.Blur = FMath::Clamp(FCString::Atof(*Text), 0.f, .02f);
            else if (Key == TEXT("hand")) Shot.Hand = FMath::Clamp(FCString::Atof(*Text), 0.f, 2.f);
            else if (Key == TEXT("rest")) Shot.Rest = FMath::Clamp(FCString::Atof(*Text), 0.f, 30.f);
            else bWell = false;
        }
        if (!bTo) Shot.To = Shot.From;
        if (!bLook2) Shot.LookTo = Shot.LookFrom;
        UPalmDirector* const Self = UPalmDirector::Of(World);
        if (!bWell || !bFrom || !bLook)
        {
            UE_LOG(LogPalmDirector, Warning, TEXT("PALM_SHOT path not understood: %s"), *FString::Join(A, TEXT(" ")));
            return;
        }
        if (!Self || !Self->Go(Shot, Who)) UE_LOG(LogPalmDirector, Display, TEXT("PALM_SHOT none tried=0 why=nobody"));
    }));

static FAutoConsoleCommandWithWorldAndArgs GPalmShotsDrive(TEXT("palm.Shots.Drive"), TEXT("The player at the wheel is filmed and drives on; once more, V, C or to get out ends it."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
    {
        APlayerController* const PC = World ? World->GetFirstPlayerController() : nullptr;
        if (!PC || !UPalmDirector::Switch(*PC)) UE_LOG(LogPalmDirector, Display, TEXT("PALM_SHOT ride: nobody drives"));
    }));
