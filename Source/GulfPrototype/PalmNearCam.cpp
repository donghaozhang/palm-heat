#include "PalmNearCam.h"
#include "GulfCharacter.h"
#include "PalmVehicle.h"
#include "PalmStreetSight.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "GeometryCollection/GeometryCollectionComponent.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

DEFINE_LOG_CATEGORY_STATIC(LogPalmNearCam, Log, All);

static TAutoConsoleVariable<int32> CVarPalmNearCam(TEXT("palm.NearCam"), 0,
    TEXT("The camera on foot when its arm is pressed short. 0: as it was (nothing read or written). 1: the arm's origin goes up and to the shoulder side, small things (walkers, thrown props, shards, the block's rubble) do not press the lens in, and his figure is not drawn for his own view when the lens is at his body. 2: the arm's part alone. 3: the hiding alone. Start switch -PalmNearCam=<0..3>, ini NearCamDefault (Config/DefaultPalmNearCam.ini)."));

static TAutoConsoleVariable<int32> CVarPalmNearCamSmall(TEXT("palm.NearCam.Small"), 1,
    TEXT("What holds the camera arm's probe while palm.NearCam is 1 or 2. 0: everything, as before. 1: walkers are passed; a loose thing (thrown prop, shard, piece of the block) is passed unless it lies on the arm's line. 2: walkers and loose things are passed altogether. Start switch -PalmNearCamSmall=<0..2>, ini SkipSmall."));

static TAutoConsoleVariable<int32> CVarPalmNearCamCars(TEXT("palm.NearCam.Cars"), 0,
    TEXT("Vehicles and the camera arm on foot while palm.NearCam is 1 or 2. 0: a vehicle does not hold the lens (as before: the lens stands beyond a car or in its cabin). 1: the lens stays a probe's length out of a vehicle's box (a car: its drawn body and its root box; a bike, boat, helicopter: its root box); not while he walks to a door, gets in or out or sits in a vehicle. Start switch -PalmNearCamCars=<0|1>, ini HoldCars."));

static TAutoConsoleVariable<int32> CVarPalmNearCamOrigin(TEXT("palm.NearCam.Origin"), 0,
    TEXT("The way of the camera arm's origin up and to the shoulder side while palm.NearCam is 1 or 2. 0: it goes to its place whatever stands there (as before). 1: its own way is swept with the probe's ball: it stops a probe's length before a wall, a low roof or (palm.NearCam.Cars 1) a vehicle. Start switch -PalmNearCamOrigin=<0|1>, ini SweepOrigin."));

static TAutoConsoleVariable<int32> CVarPalmNearCamGlide(TEXT("palm.NearCam.Glide"), 0,
    TEXT("How the lens goes OUT again while palm.NearCam is 1 or 2. 0: at once, as before (where the view passes a wall's or a car's edge the lens jumps out by up to three metres in one frame). 1: IN at once as ever (the lens is never behind what holds it), OUT eased: its distance grows to the free length within GlideSeconds, never faster than GlideSpeed cm a second, and the origin goes back with it instead of cutting. Start switch -PalmNearCamGlide=<0|1>, ini GlideOut."));

static TAutoConsoleVariable<int32> CVarPalmNearCamPosts(TEXT("palm.NearCam.Posts"), 1,
    TEXT("Lamp posts, trunks and the poles of parasols between him and the lens while palm.NearCam is 1 or 2. 0: each holds the lens like a wall, in one frame, and lets it out in another (as before). 1: the lens lets them pass and goes on behind him; only one that comes to stand right at the lens moves it, over a few frames; if he stands still behind one for PostSeconds the lens comes round before it. What has held the lens lets it out as with palm.NearCam.Glide 1, and it starts and ends softly."));

static TAutoConsoleVariable<int32> CVarPalmNearCamCarsRest(TEXT("palm.NearCam.CarsRest"), 0,
    TEXT("Which vehicles hold the lens while palm.NearCam.Cars is 1. 0: every vehicle, moving or not (as before: a car driving past behind him presses the lens in and lets it out again). 1: only a vehicle AT REST (slower than CarsRestSpeed for CarsRestSeconds; it moves again once it is CarsMoveCm away from where it stood); a moving vehicle is passed as with palm.NearCam.Cars 0; when a vehicle near him comes to rest or moves off the lens goes to its new place at CarsLensSpeed cm a second of game time (0: at once). Start switches -PalmNearCamCarsRest=<0|1>, -PalmNearCamCarsLens=<cm/s>, ini CarsRest, CarsLensSpeed."));

static TAutoConsoleVariable<int32> CVarPalmNearCamSmooth(TEXT("palm.NearCam.Smooth"), 0,
    TEXT("How the lens moves at vehicles while palm.NearCam.Cars is 1. 0: as before (it is put in its new place in one frame). 1: every move of the lens that a vehicle causes goes at a bounded speed in game time, eased at both ends (in SmoothIn, out SmoothOut cm a second); the arm is tested where it will be SmoothAhead seconds on (his own way, the view's turn) so that the lens starts in early; a body that only grazes the arm from the side moves the lens sideways (up to SmoothSide cm) instead of pulling it in; at a vehicle the origin goes to the shoulder side with the longer way; a figure that was cut stays cut for SmoothFigure seconds. 2: and a vehicle that MOVES holds the lens too (tested where it will be SmoothAhead seconds on; the lens stays in for SmoothHold seconds after it left). Start switch -PalmNearCamSmooth=<0..2>, ini SmoothCars."));

static FDelayedAutoRegisterHelper GPalmNearCamStart(EDelayedRegisterRunPhase::EndOfEngineInit, []
{
    const UPalmNearCamSettings& S = *GetDefault<UPalmNearCamSettings>();
    int32 Value = S.NearCamDefault, Small = S.SkipSmall, Cars = S.HoldCars, Origin = S.SweepOrigin, Glide = S.GlideOut, CarsRest = S.CarsRest;
    const bool bCarsRest = FParse::Value(FCommandLine::Get(), TEXT("-PalmNearCamCarsRest="), CarsRest);
    CVarPalmNearCamCarsRest->Set(FMath::Clamp(CarsRest, 0, 1), bCarsRest ? ECVF_SetByCommandline : ECVF_SetByProjectSetting);
    int32 Smooth = S.SmoothCars;
    const bool bSmoothLine = FParse::Value(FCommandLine::Get(), TEXT("-PalmNearCamSmooth="), Smooth);
    CVarPalmNearCamSmooth->Set(FMath::Clamp(Smooth, 0, 2), bSmoothLine ? ECVF_SetByCommandline : ECVF_SetByProjectSetting);
    float LensSpeed = S.CarsLensSpeed;
    if (FParse::Value(FCommandLine::Get(), TEXT("-PalmNearCamCarsLens="), LensSpeed)) GetMutableDefault<UPalmNearCamSettings>()->CarsLensSpeed = FMath::Max(0.f, LensSpeed);
    const bool bGlideLine = FParse::Value(FCommandLine::Get(), TEXT("-PalmNearCamGlide="), Glide);
    CVarPalmNearCamGlide->Set(FMath::Clamp(Glide, 0, 1), bGlideLine ? ECVF_SetByCommandline : ECVF_SetByProjectSetting);
    const bool bLine = FParse::Value(FCommandLine::Get(), TEXT("-PalmNearCam="), Value);
    const bool bSmall = FParse::Value(FCommandLine::Get(), TEXT("-PalmNearCamSmall="), Small);
    const bool bCars = FParse::Value(FCommandLine::Get(), TEXT("-PalmNearCamCars="), Cars);
    const bool bOrigin = FParse::Value(FCommandLine::Get(), TEXT("-PalmNearCamOrigin="), Origin);
    Value = FMath::Clamp(Value, 0, 3);
    CVarPalmNearCam->Set(Value, bLine ? ECVF_SetByCommandline : ECVF_SetByProjectSetting);
    CVarPalmNearCamSmall->Set(FMath::Clamp(Small, 0, 2), bSmall ? ECVF_SetByCommandline : ECVF_SetByProjectSetting);
    CVarPalmNearCamCars->Set(FMath::Clamp(Cars, 0, 1), bCars ? ECVF_SetByCommandline : ECVF_SetByProjectSetting);
    CVarPalmNearCamOrigin->Set(FMath::Clamp(Origin, 0, 1), bOrigin ? ECVF_SetByCommandline : ECVF_SetByProjectSetting);
    UE_LOG(LogPalmNearCam, Display, TEXT("PALM_NEARCAM start value=%d from=%s now=%d small=%d cars=%d origin=%d glide=%d cars_rest=%d lens_speed=%.0f smooth=%d in=%.0f out=%.0f ahead=%.2f side=%.0f"), Value, bLine ? TEXT("command-line") : TEXT("config"),
        CVarPalmNearCam.GetValueOnGameThread(), CVarPalmNearCamSmall.GetValueOnGameThread(), CVarPalmNearCamCars.GetValueOnGameThread(), CVarPalmNearCamOrigin.GetValueOnGameThread(),
        CVarPalmNearCamGlide.GetValueOnGameThread(), CVarPalmNearCamCarsRest.GetValueOnGameThread(), S.CarsLensSpeed,
        CVarPalmNearCamSmooth.GetValueOnGameThread(), S.SmoothIn, S.SmoothOut, S.SmoothAhead, S.SmoothSide);
});

namespace
{

    struct FPalmArmDoor : USpringArmComponent { using USpringArmComponent::UpdateDesiredArmLocation; };
    void UpdateArm(USpringArmComponent& Arm, float Dt)
    {
        (Arm.*(&FPalmArmDoor::UpdateDesiredArmLocation))(Arm.bDoCollisionTest, Arm.bEnableCameraLag, Arm.bEnableCameraRotationLag, Dt);
    }
    FVector LensOf(const USpringArmComponent& Arm)
    {
        return Arm.GetSocketTransform(USpringArmComponent::SocketName, RTS_World).GetLocation();
    }

    bool Walker(const FHitResult& Hit)
    {
        const AActor* Actor = Hit.GetActor();
        return Actor && Actor->IsA<APawn>() && !Actor->IsA<APalmVehicle>();
    }
    bool LooseThing(const FHitResult& Hit)
    {
        const AActor* Actor = Hit.GetActor();
        const UPrimitiveComponent* Part = Hit.GetComponent();
        if (!Part || (Actor && Actor->IsA<APawn>())) return false;
        return Part->IsA<UGeometryCollectionComponent>() || Part->IsSimulatingPhysics();
    }

    struct FPalmCarBox
    {
        FTransform ToWorld;
        FBox Root = FBox(ForceInit), Drawn = FBox(ForceInit);

        FVector Ahead = FVector::ZeroVector;
        bool bAhead = false, bMoves = false;
    };
    bool GPalmMoverHeld = false;
    int32 GPalmPosts = 0;           // 0: a post holds the lens like a wall. 1: it is let past. 2: only if it stands nearer to him than to the lens
    bool GPalmPostHeld = false;

    float GPalmAheadKeep = 0.f;
    typedef TArray<FPalmCarBox, TInlineAllocator<8>> FPalmCarBoxes;

    void CarBoxes(UWorld& World, const AActor* Subject, const FVector& Near, float Reach, FPalmCarBoxes& Out, const TMap<FObjectKey, FPalmCarRest>* Standing,
        const TMap<FObjectKey, FPalmCarRest>* Seen = nullptr, const FVector& HeroVel = FVector::ZeroVector, float Ahead = 0.f)
    {
        bool bChecked = false, bHeadroom = false;
        for (TActorIterator<APalmVehicle> It(&World); It; ++It)
        {
            const APalmVehicle* V = *It;
            const UBoxComponent* Hull = V ? Cast<UBoxComponent>(V->GetRootComponent()) : nullptr;
            if (!Hull || V->IsHidden() || FVector::DistSquared(V->GetActorLocation(), Near) > FMath::Square(double(Reach))) continue;
            // Road cars already have a roof-aware view in CalcCamera. Feeding
            // the same box into this arm first hides the character before
            // that view can move. Keep the old solver in confined interiors.
            if (FPalmStreetSight::Covers(*V))
            {
                if (!bChecked)
                {
                    // Only an actual ceiling should force the bonnet camera
                    // back into the spring. The pivot can start inside the
                    // walker's own capsule or the edge of an open car door.
                    FHitResult Roof;
                    bHeadroom = !World.LineTraceSingleByObjectType(Roof,
                        Near + FVector(0.,0.,46.), Near + FVector(0.,0.,215.),
                        FCollisionObjectQueryParams(ECC_WorldStatic),
                        FCollisionQueryParams(SCENE_QUERY_STAT(PalmNearCamRoof),false,Subject));
                    bChecked = true;
                }
                if (bHeadroom) continue;
            }
            if (Standing)
            {
                const FPalmCarRest* Known = Standing->Find(FObjectKey(V));
                if (!Known || !Known->bRest) continue;
            }
            FPalmCarBox Box;
            Box.ToWorld = Hull->GetComponentTransform();
            const FVector Half = Hull->GetUnscaledBoxExtent();
            Box.Root = FBox(-Half, Half);
            if (V->GetVehicleKind() == EPalmVehicleKind::Car)
            {
                TInlineComponentArray<UStaticMeshComponent*> Meshes(V);
                for (const UStaticMeshComponent* Mesh : Meshes)
                {
                    if (!Mesh || !Mesh->IsRegistered() || !Mesh->IsVisible() || !Mesh->GetStaticMesh()) continue;
                    Box.Drawn += Mesh->GetStaticMesh()->GetBoundingBox().TransformBy(Mesh->GetComponentTransform().GetRelativeTransform(Box.ToWorld));
                }
            }
            if (Seen)
            {
                const FPalmCarRest* K = Seen->Find(FObjectKey(V));
                Box.bMoves = K && !K->bRest;
                if (Ahead > 0.f)
                {
                    FVector Rel = (K ? K->Vel : FVector::ZeroVector) - HeroVel;
                    Rel.Z = 0.;
                    Box.Ahead = Box.ToWorld.InverseTransformVector(Rel.GetClampedToMaxSize(3000.) * Ahead);
                    Box.bAhead = !Box.Ahead.IsNearlyZero(0.5);
                }
            }
            Out.Add(Box);
        }
    }

    float EnterBox(const FBox& Box, const FVector& A, const FVector& B)
    {
        double T0 = 0., T1 = 1.;
        const FVector D = B - A;
        for (int32 Axis = 0; Axis < 3; ++Axis)
        {
            const double Lo = Box.Min[Axis] - A[Axis], Hi = Box.Max[Axis] - A[Axis];
            if (FMath::Abs(D[Axis]) < 1.e-6) { if (Lo > 0. || Hi < 0.) return 2.f; continue; }
            double Ta = Lo / D[Axis], Tb = Hi / D[Axis];
            if (Ta > Tb) Swap(Ta, Tb);
            T0 = FMath::Max(T0, Ta);
            T1 = FMath::Min(T1, Tb);
            if (T0 > T1) return 2.f;
        }
        return float(T0);
    }

    float BoxWay(const FBox& Box, const FVector& A, const FVector& B, double Grow)
    {
        const FVector Half = Box.GetExtent(), Q = (A - Box.GetCenter()).GetAbs() - Half;
        const double Out = FMath::Max3(Q.X, Q.Y, Q.Z);
        const double By = FMath::Max(FMath::Min(Grow, Out - 0.5), 0.1 - Half.GetMin());
        return EnterBox(Box.ExpandBy(By), A, B);
    }
    float CarWay(const FPalmCarBoxes& Cars, const FVector& From, const FVector& To, float Grow, bool* bMover = nullptr)
    {
        float Way = 1.f;
        for (const FPalmCarBox& Car : Cars)
        {
            const FVector A = Car.ToWorld.InverseTransformPosition(From), B = Car.ToWorld.InverseTransformPosition(To);
            const double Pad = double(Grow) / FMath::Max(0.01, double(Car.ToWorld.GetMaximumAxisScale()));
            float Mine = 1.f;
            if (Car.Drawn.IsValid) Mine = FMath::Min(Mine, BoxWay(Car.Drawn, A, B, Pad));
            Mine = FMath::Min(Mine, BoxWay(Car.Root, A, B, Pad));
            if (Car.bAhead)
            {
                const float Keep = FMath::Min(1.f, GPalmAheadKeep / FMath::Max(1.f, float((To - From).Size())));
                if (Mine > Keep)
                {

                    float Soon = 1.f;
                    for (int32 Step = 1; Step <= 6; ++Step)
                    {
                        const FVector Off = Car.Ahead * (double(Step) / 6.);
                        const FVector A2 = A - Off, B2 = B - Off;
                        if (Car.Drawn.IsValid) Soon = FMath::Min(Soon, BoxWay(Car.Drawn, A2, B2, Pad));
                        Soon = FMath::Min(Soon, BoxWay(Car.Root, A2, B2, Pad));
                    }
                    Mine = FMath::Min(Mine, FMath::Max(Soon, Keep));
                }
            }
            if (Mine < Way)
            {
                Way = Mine;
                if (bMover) *bMover = Car.bMoves;
            }
        }
        return Way;
    }

    /** Among the seats, or under the bonnet. */
    bool InCar(const FPalmCarBoxes& Cars, const FVector& Point, double Pad)
    {
        for (const FPalmCarBox& Car : Cars)
            if ((Car.Drawn.IsValid ? Car.Drawn : Car.Root).ExpandBy(Pad).IsInside(Car.ToWorld.InverseTransformPosition(Point))) return true;
        return false;
    }

    /** A post, a trunk, the pole of a parasol: clear on either hand and behind it. 0: it is none. 1: it is, somewhere on the way. 2: the lens would stand right at it. */
    int32 ThinPost(UWorld& World, const FHitResult& Hit, const FVector& From, const FVector& To, ECollisionChannel Channel, const FCollisionQueryParams& Query)
    {
        const double Length = (To - From).Size(), At = (Hit.Location - From).Size();
        if (Hit.bStartPenetrating) return 0;
        const FVector Dir = (To - From) / Length, Across = FVector::CrossProduct(FVector::UpVector, Dir).GetSafeNormal();
        const FVector Before = From + Dir * FMath::Max(0., At - 40.), Behind = From + Dir * FMath::Min(Length, At + 80.);
        const double Middle = FVector::DotProduct(Hit.ImpactNormal, Across) * -30.;     // it may only graze the arm: its own middle is further that way
        for (int32 Hand = 0; Hand < 2; ++Hand)
        {
            FHitResult Beside;
            const FVector Off = Across * (Middle + (Hand == 0 ? -50. : 50.));
            if (World.SweepSingleByChannel(Beside, Before + Off, Behind + Off, FQuat::Identity, Channel, FCollisionShape::MakeSphere(6.f), Query) && !Walker(Beside) && !LooseThing(Beside)) return 0;
        }
        return At > Length - 45. ? 2 : 1;
    }

    float FreeWay(UWorld& World, const FVector& From, const FVector& To, float Probe, ECollisionChannel Channel, const AActor* Hero, int32 Small, bool bComplex, int32& Skipped,
        const FPalmCarBoxes& Cars, float CarPad, bool& bCar)
    {
        const double Length = (To - From).Size();
        if (Length < 1.) return 1.f;
        FCollisionQueryParams Query(FName(TEXT("PalmNearCam")), bComplex, Hero);
        const FCollisionShape Ball = FCollisionShape::MakeSphere(Probe);
        float Way = 1.f;
        const FVector Dir = (To - From) / Length;
        double Past = 0.;       // cm of the way: a post before that is let past, and not all that is made of one piece with it
        for (int32 Try = 0; Try < 24; ++Try)
        {
            FHitResult Hit;
            if (!World.SweepSingleByChannel(Hit, From + Dir * Past, To, FQuat::Identity, Channel, Ball, Query)) { Way = 1.f; break; }
            if (Past > 0. && Hit.bStartPenetrating) break;
            Way = float(FMath::Clamp((Hit.Location - From).Size() / Length, 0., 1.));
            if (Small == 0) break;
            if (Walker(Hit)) Query.AddIgnoredActor(Hit.GetActor());
            else if (LooseThing(Hit)) Query.AddIgnoredComponent(Hit.GetComponent());
            else if (const int32 Post = GPalmPosts != 0 ? ThinPost(World, Hit, From, To, Channel, Query) : 0)
            {
                if (Post == 2 || (GPalmPosts == 2 && Way > 0.45f)) { GPalmPostHeld = true; break; }
                Past = Length * Way + 60.;
                if (Past >= Length) { Way = 1.f; break; }
            }
            else break;
            ++Skipped;
        }
        if (Small == 1 && Way > 0.f)
        {

            FCollisionQueryParams Line(FName(TEXT("PalmNearCamLine")), bComplex, Hero);
            const FVector End = From + (To - From) * Way;
            Past = 0.;
            for (int32 Try = 0; Try < 12 && Past < Length * Way; ++Try)
            {
                FHitResult Hit;
                if (!World.LineTraceSingleByChannel(Hit, From + Dir * Past, End, Channel, Line)) break;
                if (Walker(Hit)) { Line.AddIgnoredActor(Hit.GetActor()); continue; }
                if (GPalmPosts != 0 && !LooseThing(Hit) && ThinPost(World, Hit, From, To, Channel, Line) == 1) { Past = (Hit.Location - From).Size() + 60.; continue; }
                Way = FMath::Min(Way, float(FMath::Max(0., (Hit.Location - From).Size() - Probe - 2.) / Length));
                break;
            }
        }
        if (Cars.Num() > 0)
        {
            bool bMover = false;
            const float Car = CarWay(Cars, From, To, Probe + CarPad, &bMover);
            if (Car < Way) { Way = FMath::Max(0.f, Car); bCar = true; if (bMover) GPalmMoverHeld = true; }
        }
        return Way;
    }
}

bool UPalmNearCam::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
    return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UPalmNearCam::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmNearCam, STATGROUP_Tickables); }

FString UPalmNearCam::Line() const
{
    return FString::Printf(TEXT("mode=%d active=%d alpha=%.3f want=%.3f free=%.1f full=%.1f way=%.3f lens_axis=%.1f hidden=%d parts=%d aim=%d boarding=%d skipped=%d changes=%d cars=%d car=%d origin_way=%.3f"),
        Mode, bActive ? 1 : 0, Alpha, Want, Free, Full, Way, LensAxis, bHidden ? 1 : 0, Hid.Num(), bAim ? 1 : 0, bBoarding ? 1 : 0, Skipped, Changes, CarsNear, bCar ? 1 : 0, OriginWay) +
        FString::Printf(TEXT(" glide=%d post=%d"), bShort && (CVarPalmNearCamGlide.GetValueOnGameThread() != 0 || CVarPalmNearCamPosts.GetValueOnGameThread() != 0) && Shown < Free - 0.5f ? 1 : 0, GPalmPostHeld ? 1 : 0) +
        FString::Printf(TEXT(" rest=%d stand=%d roll=%d shift=%d"), bRestRule ? 1 : 0, Standing, Rolling, bShift ? 1 : 0) +
        FString::Printf(TEXT(" smooth=%d dodge=%.1f shoulder=%d hold=%.2f speed=%.0f"), SmoothRule, Dodge, Shoulder < 0.f ? -1 : 1, HoldLeft, GoSpeed);
}

void UPalmNearCam::Say(const TCHAR* Why)
{
    ++Changes;
    UE_LOG(LogPalmNearCam, Display, TEXT("PALM_NEARCAM state %s why=%s frame=%llu"), *Line(), Why, (unsigned long long)GFrameCounter);
}

FString UPalmNearCam::Status(UObject* WorldContext)
{
    const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
    const UPalmNearCam* Self = World ? World->GetSubsystem<UPalmNearCam>() : nullptr;
    return Self ? Self->Line() : FString(TEXT("none"));
}

bool UPalmNearCam::FigureHidden(const UObject* WorldContext)
{
    const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
    const UPalmNearCam* Self = World ? World->GetSubsystem<UPalmNearCam>() : nullptr;
    return Self && Self->bHidden;
}

void UPalmNearCam::HideParts(AGulfCharacter& H)
{

    TInlineComponentArray<UPrimitiveComponent*> Parts(&H);
    for (UPrimitiveComponent* Part : Parts)
    {
        if (!Part || Part->bOwnerNoSee) continue;
        if (Part->CastShadow && !Part->bCastHiddenShadow) { Part->SetCastHiddenShadow(true); Shadowed.AddUnique(Part); }
        Part->SetOwnerNoSee(true);
        Hid.AddUnique(Part);
    }
    bHidden = true;
}

void UPalmNearCam::ShowParts()
{

    const AGulfCharacter* H = Hero.Get();
    const bool bGameHidesOutfit = H && H->IsFirstPerson() && !H->IsParachuteOpen();
    for (const TWeakObjectPtr<UPrimitiveComponent>& Weak : Hid)
    {
        UPrimitiveComponent* Part = Weak.Get();
        if (!Part) continue;
        if (bGameHidesOutfit && Part->GetFName() == FName(TEXT("Outfit"))) continue;
        Part->SetOwnerNoSee(false);
    }
    for (const TWeakObjectPtr<UPrimitiveComponent>& Weak : Shadowed)
    {
        if (UPrimitiveComponent* Part = Weak.Get()) Part->SetCastHiddenShadow(false);
    }
    Hid.Reset();
    Shadowed.Reset();
    bHidden = false;
}

void UPalmNearCam::ReleaseArm()
{
    if (!bWrote) return;
    bWrote = false;
    USpringArmComponent* A = Arm.Get();
    if (!A) return;

    const AGulfCharacter* H = Hero.Get();
    const bool bHeroWrote = H && (H->IsFirstPerson() || H->IsParachuteOpen());
    if (!bHeroWrote)
    {
        if (A->SocketOffset.Equals(WroteSocket, 0.001)) A->SocketOffset = BaseSocket;
        if (FMath::IsNearlyEqual(A->TargetArmLength, WroteLength, 0.001f)) A->TargetArmLength = BaseLength;
    }
    if (A->TargetOffset.Equals(WroteTarget, 0.001)) A->TargetOffset = BaseTarget;

    A->bDoCollisionTest = !H || H->IsParachuteOpen() || !H->IsFirstPerson();
    UpdateArm(*A, 0.f);
}

void UPalmNearCam::Release(const TCHAR* Why)
{
    const bool bHad = bWrote || bHidden || bActive;
    ReleaseArm();
    if (bHidden) ShowParts();
    Alpha = Want = 0.f;
    Way = OriginWay = 1.f;
    Shown = GlideGo = PostFor = 0.f;
    bShort = false;
    CarsNear = 0;
    bActive = bBoarding = bCar = false;
    bHaveRel = bShift = false;
    ShiftLeft = 0.f;
    Dodge = HoldLeft = GoSpeed = HideLeft = YawRate = ShownAlpha = ShiftGap = 0.f;
    SinceShown = 1000.f;
    Shoulder = 1.f;
    bVehicleWas = bGoIn = false;
    if (bHad) Say(Why);
}

bool UPalmNearCam::FollowCars(UWorld& World, const FVector& At, float Dt, const UPalmNearCamSettings& S, const TCHAR*& Why)
{

    bool bNear = false;
    ++RestStamp;
    Standing = Rolling = 0;
    const double Reach = double(S.CarReach) + 300.;
    for (TActorIterator<APalmVehicle> It(&World); It; ++It)
    {
        const APalmVehicle* V = *It;
        const UBoxComponent* Hull = V ? Cast<UBoxComponent>(V->GetRootComponent()) : nullptr;
        if (!Hull || V->IsHidden()) continue;
        const FVector Now = V->GetActorLocation();
        if (FVector::DistSquared(Now, At) > FMath::Square(Reach)) continue;
        const FObjectKey Key(V);
        FPalmCarRest* Known = Rest.Find(Key);
        if (!Known)
        {
            Known = &Rest.Add(Key);
            Known->bRest = V->GetSpeedKmh() / 0.036f < S.CarsRestSpeed;
            Known->Timer = Known->bRest ? S.CarsRestSeconds : 0.f;
            Known->Anchor = Now;
        }
        else if (Dt > 1.e-4f)
        {
            const float Speed = float((Now - Known->At).Size()) / Dt;
            const bool bWas = Known->bRest;
            Known->Vel = (Now - Known->At) / double(Dt);
            Known->Timer = Speed < S.CarsRestSpeed ? FMath::Min(Known->Timer + Dt, S.CarsRestSeconds) : 0.f;
            if (Known->Timer >= S.CarsRestSeconds - 1.e-4f)
            {
                Known->bRest = true;
                Known->Anchor = Now;
            }
            else if (bWas && FVector::DistSquared(Now, Known->Anchor) > FMath::Square(double(S.CarsMoveCm))) Known->bRest = false;
            if (Known->bRest != bWas || (bWas && Speed >= S.CarsRestSpeed))
            {

                const FTransform& ToWorld = Hull->GetComponentTransform();
                const FVector Q = ToWorld.InverseTransformPosition(At).GetAbs() - Hull->GetUnscaledBoxExtent();
                const double Out = FVector(FMath::Max(Q.X, 0.), FMath::Max(Q.Y, 0.), FMath::Max(Q.Z, 0.)).Size() * ToWorld.GetMaximumAxisScale();
                if (Out < double(S.CarsNearCm))
                {
                    bNear = true;
                    if (Known->bRest != bWas) Why = Known->bRest ? TEXT("car came to rest") : TEXT("car moved off");
                }
            }
        }
        Known->At = Now;
        Known->Stamp = RestStamp;
        if (Known->bRest) ++Standing; else ++Rolling;
    }
    for (auto It = Rest.CreateIterator(); It; ++It)
    {
        if (It->Value.Stamp != RestStamp) It.RemoveCurrent();
    }
    return bNear;
}

void UPalmNearCam::Tick(float DeltaTime)
{
    Mode = FMath::Clamp(CVarPalmNearCam.GetValueOnGameThread(), 0, 3);
    if (Mode == 0)
    {
        if (Rest.Num() > 0) Rest.Reset();
        bRestRule = false;
        SmoothRule = 0;
        Standing = Rolling = 0;
        if (bWrote || bHidden || bActive) Release(TEXT("off"));
        return;
    }
    UWorld* World = GetWorld();
    APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
    AGulfCharacter* H = PC ? Cast<AGulfCharacter>(PC->GetPawn()) : nullptr;
    const UPalmNearCamSettings& S = *GetDefault<UPalmNearCamSettings>();

    bRestRule = Mode != 3 && CVarPalmNearCamCars.GetValueOnGameThread() != 0 && CVarPalmNearCamCarsRest.GetValueOnGameThread() != 0;
    bool bSwitchNear = false;
    const TCHAR* SwitchWhy = nullptr;
    const APawn* Pawn = PC ? PC->GetPawn() : nullptr;

    SmoothRule = Mode != 3 && CVarPalmNearCamCars.GetValueOnGameThread() != 0 ? FMath::Clamp(CVarPalmNearCamSmooth.GetValueOnGameThread(), 0, 2) : 0;
    const bool bSmoothRule = SmoothRule != 0;
    if ((bRestRule || bSmoothRule) && World && Pawn) bSwitchNear = FollowCars(*World, Pawn->GetActorLocation(), DeltaTime, S, SwitchWhy);
    else
    {
        if (Rest.Num() > 0) Rest.Reset();
        Standing = Rolling = 0;
    }

    if (!H || H->IsDead() || H->IsFirstPerson() || H->IsParachuteOpen() || PC->GetViewTarget() != H || H->GetAttachParentActor())
    {
        if (bWrote || bHidden || bActive) Release(!H ? TEXT("no hero") : H->IsDead() ? TEXT("dead") : H->IsFirstPerson() ? TEXT("first person") : H->IsParachuteOpen() ? TEXT("parachute") : TEXT("view elsewhere"));
        return;
    }
    if (Hero.Get() != H)
    {
        if (bWrote || bHidden) Release(TEXT("another hero"));
        Hero = H;
        Arm = H->FindComponentByClass<USpringArmComponent>();
    }
    USpringArmComponent* A = Arm.Get();
    if (!A) return;
    const bool bWasActive = bActive, bWasPressed = Alpha > 0.f, bWasHidden = bHidden, bWasBoarding = bBoarding;
    bActive = true;
    bAim = H->IsAiming();

    bBoarding = H->IsBoardWalking();
    Skipped = 0;
    CarsNear = 0;
    bCar = false;
    OriginWay = 1.f;
    bShift = false;
    ShiftGap = 0.f;

    if (Mode == 3)
    {
        ReleaseArm();
        bHaveRel = false;
        ShiftLeft = 0.f;
    }
    else
    {

        if (!bWrote) { BaseSocket = A->SocketOffset; BaseTarget = A->TargetOffset; BaseLength = A->TargetArmLength; }
        else
        {
            if (!A->SocketOffset.Equals(WroteSocket, 0.001)) BaseSocket = A->SocketOffset;
            if (!A->TargetOffset.Equals(WroteTarget, 0.001)) BaseTarget = A->TargetOffset;
            if (!FMath::IsNearlyEqual(A->TargetArmLength, WroteLength, 0.001f)) BaseLength = A->TargetArmLength;
        }

        const int32 Small = FMath::Clamp(CVarPalmNearCamSmall.GetValueOnGameThread(), 0, 2);
        const FVector Root = A->GetComponentLocation();
        const FRotator Rot = A->GetTargetRotation();
        const FMatrix Turn = FRotationMatrix(Rot);
        const FVector Origin = Root + BaseTarget;
        const FVector Desired = Origin - Rot.Vector() * BaseLength + Turn.TransformVector(BaseSocket);
        Full = float((Desired - Origin).Size());

        FPalmCarBoxes Cars;
        if (CVarPalmNearCamCars.GetValueOnGameThread() != 0 && !bBoarding)
        {

            if (bSmoothRule) CarBoxes(*World, H, Root, S.CarReach, Cars, (SmoothRule >= 2 || !bRestRule) ? nullptr : &Rest, &Rest, H->GetVelocity(), FMath::Max(0.f, S.SmoothAhead));
            else CarBoxes(*World, H, Root, S.CarReach, Cars, bRestRule ? &Rest : nullptr);
        }
        CarsNear = Cars.Num();
        const bool bPosts = CVarPalmNearCamPosts.GetValueOnGameThread() != 0, bGlide = bPosts || CVarPalmNearCamGlide.GetValueOnGameThread() != 0;
        // Past a post he walks, and the lens with him. Standing behind one, he is to be seen.
        const bool bStands = bWasActive && H->GetVelocity().SizeSquared2D() < 3600. && FMath::Abs(YawRate) < 20.f;
        PostFor = bPosts && bStands ? PostFor + FMath::Clamp(DeltaTime, 0.f, 0.5f) : 0.f;
        GPalmPosts = !bPosts ? 0 : PostFor < S.PostSeconds ? 1 : 2;
        GPalmPostHeld = false;
        GPalmMoverHeld = false;
        GPalmAheadKeep = FMath::Max(0.f, S.SmoothKeep);
        FVector EffSocket = BaseSocket;
        if (!bSmoothRule)
        {
            Dodge = 0.f;
            Way = FreeWay(*World, Origin, Desired, A->ProbeSize, A->ProbeChannel, H, Small, false, Skipped, Cars, S.CarPad, bCar);
        }
        else
        {

            const float Dt = FMath::Clamp(DeltaTime, 0.f, 0.5f);
            if (bWasActive && Dt > 1.e-4f)
            {
                const float Raw = FMath::Clamp(FMath::FindDeltaAngleDegrees(LastYaw, float(Rot.Yaw)) / Dt, -240.f, 240.f);
                YawRate += (Raw - YawRate) * (1.f - FMath::Exp(-Dt / 0.1f));
            }
            else YawRate = 0.f;
            LastYaw = float(Rot.Yaw);
            FRotator RotAhead = Rot;
            const float TurnBy = YawRate * FMath::Max(0.f, S.SmoothTurn);
            const bool bTurnAhead = FMath::Abs(TurnBy) > 2.f && Cars.Num() > 0;
            if (bTurnAhead) RotAhead.Yaw += TurnBy;
            const FMatrix TurnAhead = FRotationMatrix(RotAhead);
            const float Grow = A->ProbeSize + S.CarPad;

            auto CarLine = [&](float Side) -> float
            {
                const FVector Sock = BaseSocket + FVector(0., Side, 0.);
                float W = CarWay(Cars, Origin, Origin - Rot.Vector() * BaseLength + Turn.TransformVector(Sock), Grow);
                if (bTurnAhead) W = FMath::Min(W, CarWay(Cars, Origin, Origin - RotAhead.Vector() * BaseLength + TurnAhead.TransformVector(Sock), Grow));
                return W;
            };

            float NewDodge = 0.f;
            const float Most = S.SmoothSide;
            if (Most > 1.f && Cars.Num() > 0 && CarLine(0.f) < 0.999f)
            {
                float Found[2] = { -1.f, -1.f };
                for (int32 Dir = 0; Dir < 2; ++Dir)
                {
                    const float Sign = Dir == 0 ? -1.f : 1.f;
                    if (CarLine(Sign * Most) < 0.999f) continue;
                    float Lo = 0.f, Hi = Most;
                    for (int32 Try = 0; Try < 9; ++Try)
                    {
                        const float Mid = 0.5f * (Lo + Hi);
                        if (CarLine(Sign * Mid) < 0.999f) Lo = Mid; else Hi = Mid;
                    }
                    Found[Dir] = Hi + 2.f;
                }
                int32 Pick = -1;
                if (Found[0] >= 0.f && Found[1] >= 0.f)
                {
                    const int32 Was = Dodge < -0.05f ? 0 : Dodge > 0.05f ? 1 : -1;
                    Pick = Found[0] < Found[1] ? 0 : 1;
                    if (Was >= 0 && Found[Was] <= Found[1 - Was] + 20.f) Pick = Was;
                }
                else if (Found[0] >= 0.f) Pick = 0;
                else if (Found[1] >= 0.f) Pick = 1;
                if (Pick >= 0) NewDodge = (Pick == 0 ? -1.f : 1.f) * Found[Pick];
            }
            bool bCar0 = false;
            const float Way0 = FreeWay(*World, Origin, Desired, A->ProbeSize, A->ProbeChannel, H, Small, false, Skipped, Cars, S.CarPad, bCar0);
            const bool bMover0 = GPalmMoverHeld;
            Way = Way0;
            bCar = bCar0;
            if (NewDodge != 0.f)
            {

                GPalmMoverHeld = false;
                bool bCarD = false;
                const FVector SockD = BaseSocket + FVector(0., NewDodge, 0.);
                const FVector DesiredD = Origin - Rot.Vector() * BaseLength + Turn.TransformVector(SockD);
                const float FullD = float((DesiredD - Origin).Size());
                const float WayD = FreeWay(*World, Origin, DesiredD, A->ProbeSize, A->ProbeChannel, H, Small, false, Skipped, Cars, S.CarPad, bCarD);
                if (FullD * WayD > Full * Way0 + 1.f)
                {
                    EffSocket = SockD;
                    Full = FullD;
                    Way = WayD;
                    bCar = bCarD;
                }
                else
                {
                    NewDodge = 0.f;
                    GPalmMoverHeld = bMover0;
                }
            }
            Dodge = NewDodge;
            if (bTurnAhead)
            {
                const float Soon = CarWay(Cars, Origin, Origin - RotAhead.Vector() * BaseLength + TurnAhead.TransformVector(EffSocket), Grow);
                if (Soon < Way) { Way = FMath::Max(0.f, Soon); bCar = true; }
            }
        }
        Free = Full * Way;

        const float Far = FMath::Min(S.FreeFar, Full * 0.92f), Near = FMath::Min(S.FreeNear, Far - 1.f);
        Want = bBoarding ? 0.f : 1.f - FMath::SmoothStep(Near, Far, Free);

        const bool bCut = !bWasActive || (bGlide ? (LastFree - Free) > S.CutCm && !GPalmPostHeld : FMath::Abs(Free - LastFree) > S.CutCm);
        LastFree = Free;
        const float Step = bCut ? 1.f : 1.f - FMath::Exp(-FMath::Clamp(DeltaTime, 0.f, 0.5f) * 3.f / FMath::Max(0.02f, S.EaseSeconds));
        Alpha += (Want - Alpha) * Step;
        if (FMath::Abs(Want - Alpha) < 0.003f) Alpha = Want;
        Alpha = FMath::Clamp(Alpha, 0.f, 1.f);

        FVector NewTarget = BaseTarget, NewSocket = EffSocket;
        float LineLength = Full;
        if (Alpha > 0.f)
        {
            const float Scale = H->GetCapsuleComponent() ? H->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() / 92.f : 1.f;
            const FVector Side = FRotationMatrix(FRotator(0., Rot.Yaw, 0.)).GetScaledAxis(EAxis::Y);

            struct FPalmMoved
            {
                FVector Target = FVector::ZeroVector, Socket = FVector::ZeroVector;
                float Way = 1.f, Full2 = 0.f, OriginWay = 1.f;
                bool bCarLine = false;
            };
            auto Moved = [&](float Sign) -> FPalmMoved
            {
                FPalmMoved M;
                const FVector Move = (Side * (S.PivotSide * Sign) + FVector::UpVector * (S.PivotUp * Scale)) * Alpha;

                if (CVarPalmNearCamOrigin.GetValueOnGameThread() != 0)
                {
                    bool bCarAtOrigin = false;
                    const bool bHeldWas = GPalmPostHeld;        // one at his shoulder does not hold the lens
                    M.OriginWay = FreeWay(*World, Origin, Origin + Move, A->ProbeSize, A->ProbeChannel, H, Small, false, Skipped, Cars, S.CarPad, bCarAtOrigin);
                    M.OriginWay = FMath::Min(M.OriginWay, FreeWay(*World, Origin, Origin + Move, A->ProbeSize, A->ProbeChannel, H, Small, true, Skipped, Cars, S.CarPad, bCarAtOrigin));
                    GPalmPostHeld = bHeldWas;
                }
                M.Target = BaseTarget + Move * M.OriginWay;
                M.Socket = FMath::Lerp(EffSocket, FVector(EffSocket.X, S.SocketSide * Sign, S.SocketUp), Alpha);

                const FVector Origin2 = Root + M.Target;
                const FVector Desired2 = Origin2 - Rot.Vector() * BaseLength + Turn.TransformVector(M.Socket);
                M.Full2 = float((Desired2 - Origin2).Size());
                M.Way = FreeWay(*World, Origin2, Desired2, A->ProbeSize, A->ProbeChannel, H, Small, false, Skipped, Cars, S.CarPad, M.bCarLine);
                M.Way = FMath::Min(M.Way, FreeWay(*World, Origin2, Desired2, A->ProbeSize, A->ProbeChannel, H, Small, true, Skipped, Cars, S.CarPad, M.bCarLine));
                if (M.Full2 > 1.f) M.Way = FMath::Min(M.Way, Free / M.Full2);
                return M;
            };
            if (!bSmoothRule) Shoulder = 1.f;
            FPalmMoved M = Moved(Shoulder);

            if (bSmoothRule && S.SmoothShoulder > 0.f && (M.bCarLine || Shoulder < 0.f))
            {
                const bool bMoverWas = GPalmMoverHeld;
                const FPalmMoved N = Moved(-Shoulder);
                const float Mine = M.Full2 * M.Way, Other = N.Full2 * N.Way;
                if (Shoulder > 0.f ? Other > Mine + S.SmoothShoulder : Other >= Mine - 1.f)
                {
                    Shoulder = -Shoulder;
                    M = N;
                }
                else GPalmMoverHeld = bMoverWas;
            }
            OriginWay = M.OriginWay;
            NewTarget = M.Target;
            NewSocket = M.Socket;
            Way = M.Way;
            if (M.bCarLine) bCar = true;
            LineLength = M.Full2;
        }
        else if (bSmoothRule) Shoulder = 1.f;

        if (bGlide)
        {
            const float Target = LineLength * Way, Dt = FMath::Clamp(DeltaTime, 0.f, 0.5f), Top = FMath::Max(1.f, S.GlideSpeed);
            if (bWasActive && bShort && Target > Shown + 0.5f)
            {
                if (bPosts)
                {
                    GlideGo = FMath::Min3(Top, GlideGo + Top * Dt / 0.15f, (Target - Shown) * 3.f / FMath::Max(0.02f, S.GlideSeconds));
                    Shown = FMath::Min(Target, Shown + GlideGo * Dt);
                }
                else Shown = FMath::Min(Target, Shown + FMath::Max(0.f, FMath::Min((Target - Shown) * (1.f - FMath::Exp(-Dt * 3.f / FMath::Max(0.02f, S.GlideSeconds))), Top * Dt)));
            }
            else if (bWasActive && GPalmPostHeld && Target < Shown - 0.5f && Target > Shown - 150.f)
            {
                Shown = FMath::Max(Target, Shown - 0.6f * Top * Dt);        // no wall: it may go through there
                Way = 1.f; GlideGo = 0.f;
            }
            else { Shown = Target; GlideGo = 0.f; }
            if (LineLength > 1.f) Way = FMath::Clamp(Shown / LineLength, 0.f, Way);
            bShort = Shown < LineLength - 0.5f;
        }

        FVector Shift = FVector::ZeroVector;
        if (bSmoothRule)
        {

            const float Dt = FMath::Clamp(DeltaTime, 0.f, 0.5f);
            if (GPalmMoverHeld) HoldLeft = FMath::Max(0.f, S.SmoothHold);
            else HoldLeft = FMath::Max(0.f, HoldLeft - Dt);
            const FVector TargetRel = Turn.InverseTransformVector(NewTarget) + (NewSocket - FVector(BaseLength, 0., 0.)) * Way;
            const bool bVehicle = bCar || FMath::Abs(Dodge) > 0.05f || Shoulder < 0.f || HoldLeft > 0.f;
            const bool bCan = bWasActive && bHaveRel && S.SmoothIn > 0.f && !bBoarding;
            if ((bVehicle || bVehicleWas) && bCan) ShiftLeft = 1.f;
            bVehicleWas = bVehicle;
            if (ShiftLeft > 0.f && bCan)
            {
                const FVector To = TargetRel - ShownRel;
                const double Gap = To.Size();
                const bool bIn = TargetRel.Size() < ShownRel.Size() - 5.;
                double May = 0.;
                if (bIn || HoldLeft <= 0.f)
                {
                    if (bIn != bGoIn) GoSpeed = 0.f;
                    bGoIn = bIn;
                    const float Top = FMath::Max(1.f, bIn ? S.SmoothIn : S.SmoothOut);
                    const float Fits = FMath::Min(Top, float(Gap) / FMath::Max(0.01f, S.SmoothLand) + 30.f);
                    GoSpeed = FMath::Min(Fits, GoSpeed + Top * Dt / FMath::Max(0.01f, S.SmoothRise));
                    May = double(GoSpeed) * Dt;
                }
                else GoSpeed = 0.f;
                if (Gap <= May || Gap < 0.5)
                {
                    ShownRel = TargetRel;
                    ShownAlpha = Alpha * OriginWay;
                    if (!bVehicle) { ShiftLeft = 0.f; GoSpeed = 0.f; }
                }
                else
                {

                    ShownAlpha += (Alpha * OriginWay - ShownAlpha) * float(May / Gap);
                    FVector Rel = ShownRel + To * (May / Gap);

                    const FVector From = Root + NewTarget, Place = Root + Turn.TransformVector(Rel);
                    const FPalmCarBoxes NoCars;
                    bool bNoCar = false;
                    float Open = FreeWay(*World, From, Place, A->ProbeSize, A->ProbeChannel, H, Small, false, Skipped, NoCars, 0.f, bNoCar);
                    Open = FMath::Min(Open, FreeWay(*World, From, Place, A->ProbeSize, A->ProbeChannel, H, Small, true, Skipped, NoCars, 0.f, bNoCar));
                    if (Open < 1.f)
                    {
                        FVector Before = Turn.InverseTransformVector(From + (Place - From) * Open - Root);

                        bool bNarrow = false;
                        const FVector Across = Turn.GetScaledAxis(EAxis::Y);
                        for (int32 Dir = 0; Dir < 2 && !bNarrow && S.SmoothPost > 0.f; ++Dir)
                        {
                            const FVector Beside = Place + Across * (Dir == 0 ? -S.SmoothPost : S.SmoothPost);
                            bNarrow = FreeWay(*World, From, Beside, A->ProbeSize, A->ProbeChannel, H, Small, false, Skipped, NoCars, 0.f, bNoCar) >= 1.f
                                && FreeWay(*World, From, Beside, A->ProbeSize, A->ProbeChannel, H, Small, true, Skipped, NoCars, 0.f, bNoCar) >= 1.f;
                        }
                        if (bNarrow)
                        {
                            const FVector Go = Before - ShownRel;
                            const double Off = Go.Size(), Cap = double(FMath::Max(1.f, S.SmoothIn)) * Dt;
                            if (Off > Cap) Before = ShownRel + Go * (Cap / Off);
                        }
                        Rel = Before;
                    }
                    // He turned faster than the lens comes in: rather a cut than a flight through the seats of the car beside him.
                    if (bIn && FMath::Abs(YawRate) > 90.f && InCar(Cars, Root + Turn.TransformVector(Rel), S.CarPad))
                    {
                        Rel = TargetRel;
                        ShownAlpha = Alpha * OriginWay;
                        GoSpeed = 0.f;
                    }
                    ShownRel = Rel;
                    Shift = Rel - TargetRel;
                    bShift = true;
                    ShiftGap = float(Shift.Size());
                }
            }
            else
            {
                ShiftLeft = 0.f;
                GoSpeed = 0.f;
                ShownRel = TargetRel;
                ShownAlpha = Alpha * OriginWay;
            }
            bHaveRel = true;
        }
        else if (bRestRule)
        {
            const FVector TargetRel = Turn.InverseTransformVector(NewTarget) + (NewSocket - FVector(BaseLength, 0., 0.)) * Way;
            const bool bCan = bWasActive && bHaveRel && S.CarsLensSpeed > 0.f && !bBoarding;
            if (bSwitchNear && bCan) ShiftLeft = FMath::Max(0.05f, S.CarsLensSeconds);
            if (ShiftLeft > 0.f && bCan)
            {
                const float Dt = FMath::Clamp(DeltaTime, 0.f, 0.5f);
                const FVector To = TargetRel - ShownRel;
                const double Gap = To.Size(), May = double(S.CarsLensSpeed) * Dt;
                ShiftLeft -= Dt;
                if (Gap <= May || ShiftLeft <= 0.f) { ShiftLeft = 0.f; ShownRel = TargetRel; }
                else
                {
                    FVector Rel = ShownRel + To * (May / Gap);
                    const FVector From = Root + NewTarget, Place = Root + Turn.TransformVector(Rel);
                    const FPalmCarBoxes NoCars;
                    bool bNoCar = false;
                    float Open = FreeWay(*World, From, Place, A->ProbeSize, A->ProbeChannel, H, Small, false, Skipped, NoCars, 0.f, bNoCar);
                    Open = FMath::Min(Open, FreeWay(*World, From, Place, A->ProbeSize, A->ProbeChannel, H, Small, true, Skipped, NoCars, 0.f, bNoCar));
                    if (Open < 1.f) Rel = Turn.InverseTransformVector(From + (Place - From) * Open - Root);
                    ShownRel = Rel;
                    Shift = Rel - TargetRel;
                    bShift = true;
                }
            }
            else
            {
                ShiftLeft = 0.f;
                ShownRel = TargetRel;
            }
            bHaveRel = true;
        }
        else
        {
            bHaveRel = false;
            ShiftLeft = 0.f;
        }

        WroteTarget = NewTarget;
        WroteSocket = NewSocket * Way;
        if (bShift) WroteSocket += Shift;
        WroteLength = BaseLength * Way;
        A->TargetOffset = WroteTarget;
        A->SocketOffset = WroteSocket;
        A->TargetArmLength = WroteLength;
        A->bDoCollisionTest = false;
        bWrote = true;
        UpdateArm(*A, DeltaTime);
    }

    const float Scale = H->GetCapsuleComponent() ? H->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() / 92.f : 1.f;
    const FVector Lens = LensOf(*A), Centre = H->GetActorLocation();
    LensAxis = float(FMath::PointDistToSegment(Lens, Centre + FVector(0., 0., S.AxisLow * Scale), Centre + FVector(0., 0., S.AxisHigh * Scale)));

    const float Limit = FMath::Lerp(FMath::Max(S.HideBelowLow, S.HideBelow), S.HideBelow, Mode == 3 ? 0.f : SmoothRule != 0 ? ShownAlpha : Alpha);

    const float Back = Limit + FMath::Max(0.f, S.ShowAbove - S.HideBelow);

    const bool bWideBack = bShift && (SmoothRule == 0 || ShiftGap > 30.f);
    bool bHide = Mode != 2 && !bBoarding && LensAxis < (bHidden ? (bWideBack ? FMath::Max(Back, S.CarsShowAbove) : Back) : Limit);

    if (SmoothRule != 0)
    {
        const float FigDt = FMath::Clamp(DeltaTime, 0.f, 0.5f);
        if (bHide && !bHidden) HideLeft = ((bCar || bShift) && SinceShown < 2.f * S.SmoothFigure) ? FMath::Max(0.f, S.SmoothFigure) : 0.f;
        else
        {
            if (!bHide && bHidden && HideLeft > 0.f && Mode != 2 && !bBoarding) bHide = true;
            HideLeft = FMath::Max(0.f, HideLeft - FigDt);
        }
        if (!bHide && bHidden) SinceShown = 0.f;
        else if (!bHide) SinceShown = FMath::Min(SinceShown + FigDt, 1000.f);
    }
    if (bHide) HideParts(*H);
    else if (bHidden) ShowParts();

    if (bActive != bWasActive || (Alpha > 0.f) != bWasPressed || bHidden != bWasHidden || bBoarding != bWasBoarding)
    {
        Say(bHidden != bWasHidden ? (bHidden ? TEXT("figure hidden") : TEXT("figure shown")) : (Alpha > 0.f) != bWasPressed ? (Alpha > 0.f ? TEXT("origin moves") : TEXT("origin back")) :
            bBoarding != bWasBoarding ? (bBoarding ? TEXT("walk to a door") : TEXT("walk ended")) : TEXT("on"));
    }
    if (bSwitchNear && SwitchWhy) Say(SwitchWhy);
}
