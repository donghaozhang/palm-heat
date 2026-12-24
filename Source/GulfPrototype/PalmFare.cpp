#include "PalmFare.h"
#include "GulfCharacter.h"
#include "PalmAction.h"
#include "PalmClips.h"
#include "PalmMapBeachMM.h"
#include "PalmPed.h"
#include "PalmText.h"
#include "PalmVehicle.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

#include "PalmMapBeach_Lanes.inl"

DEFINE_LOG_CATEGORY_STATIC(LogPalmFare, Log, All);

namespace
{
TAutoConsoleVariable<int32> CVarFare(TEXT("palm.Fare"), 1,
    TEXT("1 = now and then somebody at the kerb waves for a lift while he drives, and pays for it. 0 = nobody does. Start switch -PalmFare=."));

constexpr float Standing = 3.f, Leaving = 8.f;      // km/h: slower he stands, faster he drives off
constexpr double Reach = 900.;                      // how far from the car somebody walks to it, cm
constexpr double There = 1500.;                     // how near to the place he has to stop
constexpr double Opens = .35, Sits = 1.4, Shuts = 1.8;      // seconds after the hand is on the door

// How far a place is from the middle of the nearest lane, which way that lane goes, and the pavement beside it.
double FromRoad(const FVector& P, FVector* Way = nullptr, FVector* Pavement = nullptr)
{
    double Least = UE_BIG_NUMBER;
    for (const PalmMapBeach::FLane& L : PalmMapBeach::Lanes)
    {
        const FVector A(double(L.az) * 100., double(L.ax) * 100., P.Z), B(double(L.bz) * 100., double(L.bx) * 100., P.Z);
        const FVector On = FMath::ClosestPointOnSegment(P, A, B);
        const double Far = FVector::Dist(P, On);
        if (Far >= Least) continue;
        Least = Far;
        const FVector Along = (B - A).GetSafeNormal2D();
        if (Way) *Way = Along;
        if (Pavement) *Pavement = On + FVector(-Along.Y, Along.X, 0.) * (double(L.kerbRoom) * 100. + 150.);
    }
    return Least;
}

// The upright box round what a walker ran into, as it stands there. Nothing for walls and other things that are too long to walk round.
bool BoxOf(const FHitResult& Hit, FTransform& OutFrame, FVector2D& OutHalf)
{
    if (const APalmVehicle* Other = Cast<APalmVehicle>(Hit.GetActor()))
    {
        OutFrame = FTransform(FRotator(0., Other->GetActorRotation().Yaw, 0.), Other->GetActorLocation());
        const UBoxComponent* const Hull = Cast<UBoxComponent>(Other->GetRootComponent());      // what people really run into
        OutHalf = FVector2D(Hull ? Hull->GetScaledBoxExtent() : Other->GetHullExtentOld());
        return true;
    }
    const UPrimitiveComponent* Thing = Hit.GetComponent();
    if (!Thing) return false;
    FBox Box = Thing->Bounds.GetBox();
    if (const UInstancedStaticMeshComponent* Many = Cast<UInstancedStaticMeshComponent>(Thing))
    {
        FTransform One;
        if (!Many->GetStaticMesh() || !Many->GetInstanceTransform(Hit.Item, One, true)) return false;
        Box = Many->GetStaticMesh()->GetBoundingBox().TransformBy(One);
    }
    OutFrame = FTransform(Box.GetCenter());
    OutHalf = FVector2D(Box.GetExtent());
    return OutHalf.GetMax() < 450.;
}

// Whether a straight way crosses a box round the origin.
bool Crosses(const FVector2D& A, const FVector2D& B, const FVector2D& Half)
{
    return FMath::LineBoxIntersection(FBox(FVector(-Half, -1.), FVector(Half, 1.)), FVector(A, 0.), FVector(B, 0.), FVector(B - A, 0.));
}

// A parked car, a hedge or a bin between a walker and the next place on the way: round it by the shorter side, past one or two of its corners.
// Path is in Frame. Taxi is the car they want to get into, whose sides the path knows already.
void WayRound(TArray<FVector, TInlineAllocator<4>>& Path, const FTransform& Frame, ACharacter& Ped, const APalmVehicle* Taxi)
{
    FCollisionQueryParams Query(NAME_None, false, &Ped);
    if (Taxi) Query.AddIgnoredActor(Taxi);
    const FVector Lift(0., 0., 25.);        // over the kerb
    FVector From = Ped.GetActorLocation();
    int32 I = 0;
    for (int32 Look = 0; Look < 12 && I < Path.Num() && Path.Num() < 9; ++Look)
    {
        FVector To = Frame.TransformPosition(Path[I]);
        To.Z = From.Z;
        FHitResult Hit;
        FTransform Its;
        FVector2D Half;
        const bool bHit = Ped.GetWorld()->SweepSingleByChannel(Hit, From + Lift, To + Lift, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(32.f, 62.f), Query);
        if (bHit && Cast<ACharacter>(Hit.GetActor()))
        {
            Query.AddIgnoredActor(Hit.GetActor());      // people make room
            continue;
        }
        if (bHit && BoxOf(Hit, Its, Half))
        {
            const FVector2D A(Its.InverseTransformPosition(From)), B(Its.InverseTransformPosition(To)), Near = Half + 20., Out = Half + 60.;
            const FVector2D Corners[] = {{Out.X, Out.Y}, {Out.X, -Out.Y}, {-Out.X, -Out.Y}, {-Out.X, Out.Y}};       // one after the other round it
            double Full[4];         // where another car stands already, rather the other way round
            for (int32 C = 0; C < 4; ++C)
            {
                FVector Spot = Its.TransformPosition(FVector(Corners[C], 0.));
                Spot.Z = From.Z + Lift.Z;
                Full[C] = Ped.GetWorld()->OverlapBlockingTestByChannel(Spot, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(32.f, 62.f), Query) ? 5000. : 0.;
            }
            double Least = UE_BIG_NUMBER;
            int32 First = -1, Last = -1;
            for (int32 C = 0; C < 4; ++C)
                for (const int32 Step : {0, 1, 3})
                {
                    const int32 D = (C + Step) % 4;
                    const double Long = FVector2D::Distance(A, Corners[C]) + FVector2D::Distance(Corners[C], Corners[D]) + FVector2D::Distance(Corners[D], B) + Full[C] + Full[D];
                    if (Long >= Least || Crosses(A, Corners[C], Near) || Crosses(Corners[D], B, Near)) continue;
                    Least = Long;
                    First = C;
                    Last = D;
                }
            const auto At = [&](int32 C) { return Frame.InverseTransformPosition(Its.TransformPosition(FVector(Corners[C], 0.))); };
            if (First >= 0)
            {
                if (Last != First) Path.Insert(At(Last), I);
                Path.Insert(At(First), I);
                continue;       // is the way to that corner free?
            }
        }
        From = To;
        ++I;
    }
}

const TCHAR* Voice(const APalmPed& Ped, const TCHAR* Man, const TCHAR* Woman) { return Ped.GetRosterIndex() < 40 ? Man : Woman; }

UPalmFare* Fares(const UWorld* World) { return World ? World->GetSubsystem<UPalmFare>() : nullptr; }

FAutoConsoleCommandWithWorldAndArgs CmdFareNow(TEXT("palm.Fare.Now"), TEXT("palm.Fare.Now [m]: the nearest free passer-by stands at the kerb so many metres ahead of his car (30) and waves"),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World) { if (UPalmFare* F = Fares(World)) F->Ask(A.Num() ? FCString::Atof(*A[0]) * 100.f : 3000.f); }));
FAutoConsoleCommandWithWorldAndArgs CmdFareTo(TEXT("palm.Fare.To"), TEXT("palm.Fare.To M: who rides with him gets out so many metres ahead of the car"),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World) { if (UPalmFare* F = Fares(World)) F->Shorten(A.Num() ? FCString::Atof(*A[0]) * 100.f : 5000.f); }));
}

void UPalmFare::Deinitialize()
{
    Stage = EStage::None;
    Super::Deinitialize();
}

void UPalmFare::Go(EStage To)
{
    static const TCHAR* const Names[] = {TEXT("none"), TEXT("waves"), TEXT("comes"), TEXT("rides"), TEXT("leaves")};
    Stage = To;
    Since = GetWorld()->GetTimeSeconds();
    DoorAt = -1.;
    const APalmPed* Ped = Who.Get();
    const APalmVehicle* Taxi = Car.Get();
    UE_LOG(LogPalmFare, Display, TEXT("PALM_FARE %s who=%d car=%s apart_cm=%.0f row=%d"), Names[int32(To)], Ped ? Ped->GetRosterIndex() : -1,
        Taxi ? *Taxi->GetDisplayName() : TEXT("-"), Ped && Taxi ? FVector::Dist2D(Ped->GetActorLocation(), Taxi->GetActorLocation()) : 0., Row);
}

bool UPalmFare::Pavement(const FVector& From, FVector& OutWay, FVector& OutPlace)
{
    FVector Way, Place3;
    if (FromRoad(From, &Way, &Place3) > 1500.) return false;
    OutWay = Way;
    OutPlace = Place3;
    return true;
}

// Where one stands to get in or out on the right: the place the car itself finds free there, else so far beside it.
FVector UPalmFare::DoorPlace(double Out) const
{
    const APalmVehicle& Taxi = *Car;
    FVector Place3 = FVector::ZeroVector;
    float Side = 0.f;
    if (Taxi.SelectDoor(Who.Get(), 1.f, Place3, Side) && Side > 0.f) return Place3;
    const FTransform Frame(FRotator(0., Taxi.GetActorRotation().Yaw, 0.), Taxi.GetActorLocation());
    return PalmAction::Floor(GetWorld(), Frame.TransformPosition(FVector(0., Taxi.GetHullExtentOld().Y + Out, 0.)), 94.f, Who.Get());
}

// Where they stand once they are out: beside the right door, else beside the left one, else on the pavement of that street.
FVector UPalmFare::StandsAt(APalmPed& Ped) const
{
    const FVector Right = DoorPlace(90.);
    const double Ground = Car->GetActorLocation().Z - Car->GroundOffset;
    if (FMath::Abs(Right.Z - 94. - Ground) < 80. && Car->DoorIsClear(&Ped, Right)) return Right;       // not on top of a hedge
    FVector Left = FVector::ZeroVector, Pavement = Right;
    float Side = 0.f;
    if (Car->SelectDoor(&Ped, -1.f, Left, Side)) return Left;
    if (FromRoad(Right, nullptr, &Pavement) < 1500.) return PalmAction::Floor(GetWorld(), Pavement, 94.f, &Ped);
    // In a narrow yard: behind the car or before it.
    const FTransform Frame(FRotator(0., Car->GetActorRotation().Yaw, 0.), Car->GetActorLocation());
    const double Far = Car->Dimensions.X * .5 + 60.;
    for (const double X : {-Far, Far})
    {
        const FVector Behind = PalmAction::Floor(GetWorld(), Frame.TransformPosition(FVector(X, 0., 0.)), 94.f, &Ped);
        if (FMath::Abs(Behind.Z - 94. - Ground) < 80. && Car->DoorIsClear(&Ped, Behind)) return Behind;
    }
    return Right;
}

// Out of the car, onto the pavement of that street, and along it from then on.
void UPalmFare::Out(APalmPed& Ped)
{
    const FVector At = !Car.IsValid() ? Ped.GetActorLocation() : Stage == EStage::Leaves && DoorAt >= 0. ? Kerb : StandsAt(Ped);
    Guest.Gone();
    FVector Way = FVector::ForwardVector, Pavement = At;
    const bool bStreet = FromRoad(At, &Way, &Pavement) < 1500.;
    Ped.SetActorHiddenInGame(false);
    Ped.SetActorEnableCollision(true);
    Ped.GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    Ped.Resettle(At, Way);
    if (Car.IsValid()) Ped.SetActorRotation(FRotator(0., Car->GetActorRotation().Yaw + (Stage == EStage::Leaves && bOther ? -80. : 80.), 0.));   // as they came out
    if (bStreet) Ped.Home = Ped.Goal = Pavement;
}

void UPalmFare::Free(const TCHAR* Why)
{
    UE_LOG(LogPalmFare, Display, TEXT("PALM_FARE over: %s after %.1f s"), Why, GetWorld()->GetTimeSeconds() - Since);
    if (APalmVehicle* Taxi = Car.Get()) Taxi->SetDoorOpening(1.f, 0.f);
    if (APalmPed* Ped = Who.Get())
    {
        Ped->bAsked = false;
        if (Ped->IsHidden() || !Ped->GetActorEnableCollision()) Out(*Ped);
        else if (Stage == EStage::Leaves) {}                    // on the way to the pavement already
        else if (Ped->IsAvailable() && Ped->FleeLeft <= 0.f) Ped->NextStop();
    }
    Guest.Gone();
    Who = nullptr;
    Car = nullptr;
    Stage = EStage::None;
    Next = GetWorld()->GetTimeSeconds() + FMath::FRandRange(35., 65.);
}

void UPalmFare::Take(APalmPed& Ped)
{
    Who = &Ped;
    Ped.bAsked = true;
    bHailed = false;
    GestureAt = 0.;
    Tries = 0;
    const FVector P = Ped.GetActorLocation();
    if (FromRoad(P, nullptr, &Waits) > 1500. || FVector::Dist2D(Waits, P) > 900.) Waits = P;
    Go(EStage::Waves);
}

// The one who fits best: on his side of the street, near the road, some way ahead, with nothing else to do.
void UPalmFare::Look(const APalmVehicle& Ride)
{
    const FVector At = Ride.GetActorLocation(), Way = Ride.GetActorForwardVector().GetSafeNormal2D(), Right(-Way.Y, Way.X, 0.);
    APalmPed* Best = nullptr;
    double Least = UE_BIG_NUMBER;
    for (TActorIterator<APalmPed> It(GetWorld()); It; ++It)
    {
        if (!It->MayAsk()) continue;
        const FVector P = It->GetActorLocation(), To = P - At;
        const double Ahead = FVector::DotProduct(To, Way), Beside = FVector::DotProduct(To, Right);
        if (Ahead < FMath::Max(3500., 3. * FMath::Abs(Ride.GetSignedSpeed())) || Ahead > 11000. || Beside < 150. || Beside > 1800. || FMath::Abs(To.Z) > 300.) continue;
        const double Cost = FMath::Abs(Ahead - 6000.) + 3. * Beside;
        // In a bend "ahead on the right" can be another street, or the other side of this one.
        FVector Lane;
        if (Cost < Least && FromRoad(P, &Lane) < 1100. && FVector::DotProduct(Lane, Way) > .9) { Least = Cost; Best = *It; }
    }
    if (!Best) return;
    Take(*Best);
    if (!bTold) Hero->Feedback(TEXT("Somebody ahead wants a lift: stop beside them"), 5.f);
    bTold = true;
}

void UPalmFare::Ask(float Ahead)
{
    const APlayerController* PC = GetWorld()->GetFirstPlayerController();
    APalmVehicle* Taxi = PC ? Cast<APalmVehicle>(PC->GetPawn()) : nullptr;
    if (!Taxi || Stage != EStage::None) return;
    APalmPed* Best = nullptr;
    for (TActorIterator<APalmPed> It(GetWorld()); It; ++It)
        if (It->MayAsk() && (!Best || It->GetSquaredDistanceTo(Taxi) < Best->GetSquaredDistanceTo(Taxi))) Best = *It;
    if (!Best) return;
    const FVector Way = Taxi->GetActorForwardVector().GetSafeNormal2D(), Right(-Way.Y, Way.X, 0.);
    const FVector Place3 = PalmAction::Floor(GetWorld(), Taxi->GetActorLocation() + Way * Ahead + Right * 420., 94.f, Best);
    Best->Resettle(Place3, -Way);
    Hero = Cast<AGulfCharacter>(Taxi->GetDriverCharacter());
    Car = Taxi;
    Take(*Best);
}

void UPalmFare::Shorten(float Ahead)
{
    if (Stage != EStage::Rides || !Car.IsValid()) return;
    Stop = Car->GetActorLocation() + Car->GetActorForwardVector().GetSafeNormal2D() * Ahead;
}

void UPalmFare::Wave(APalmPed& Ped, float Dt)
{
    const double Now = GetWorld()->GetTimeSeconds();
    const APalmVehicle& Taxi = *Car;
    const FVector To = Taxi.GetActorLocation() - Ped.GetActorLocation();
    const double Far = To.Size2D(), Ahead = -FVector::DotProduct(To, Taxi.GetActorForwardVector());
    // To the edge of the pavement first, unless the car is nearly there.
    const bool bSteps = Now < Since + 7. && Far > 1400. && FVector::Dist2D(Waits, Ped.GetActorLocation()) > 110.;
    if (Ped.FleeLeft <= 0.f)
    {
        Ped.Goal = bSteps ? Waits : Ped.GetActorLocation();
        Ped.Phase = bSteps ? 0.f : 1.f;
    }
    if (!bSteps) Ped.SetActorRotation(FRotator(0., FMath::FixedTurn(Ped.GetActorRotation().Yaw, To.Rotation().Yaw, 230. * Dt), 0.));
    if (Now >= GestureAt && !bSteps)
    {
        GestureAt = Now + 2.6;
        Ped.Motion.Gesture(TEXT("Wave"));
    }
    if (!bHailed && Far < 3000.)
    {
        bHailed = true;
        PalmAction::Sound(&Ped, Voice(Ped, TEXT("greet_m"), TEXT("greet_f")), .8f);
    }
    if (Now > Since + 60. || Far > 16000. || Ahead < -4000.) return Free(TEXT("he drove by"));
    if (Taxi.GetSpeedKmh() > Standing || Far > Reach + Taxi.GetHullExtentOld().X) return;

    // Round the car, if they stand on its left or right behind or before it, then to the right door.
    const FTransform Frame(FRotator(0., Taxi.GetActorRotation().Yaw, 0.), Taxi.GetActorLocation());
    const FVector Half = Taxi.GetHullExtentOld(), From = Frame.InverseTransformPosition(Ped.GetActorLocation());
    Path.Reset();
    if (From.Y < Half.Y + 20.)
    {
        const double End = (From.X < 0. ? -1. : 1.) * (Half.X + 110.);
        if (From.Y < -Half.Y - 20.) Path.Add(FVector(End, -Half.Y - 70., 0.));
        Path.Add(FVector(End, Half.Y + 80., 0.));
    }
    Path.Add(Frame.InverseTransformPosition(DoorPlace(70.)));
    WayRound(Path, Frame, Ped, &Taxi);
    Asides = 0;
    MovedFrom = Ped.GetActorLocation();
    MovedAt = Now;
    bAside = false;
    Go(EStage::Comes);
}

void UPalmFare::Come(APalmPed& Ped)
{
    const double Now = GetWorld()->GetTimeSeconds();
    APalmVehicle& Taxi = *Car;
    const FTransform Frame(FRotator(0., Taxi.GetActorRotation().Yaw, 0.), Taxi.GetActorLocation());
    if (DoorAt < 0. && Taxi.GetSpeedKmh() > Leaving) return Go(EStage::Waves);      // not yet, then
    if (DoorAt < 0.)
    {
        const FVector P = Ped.GetActorLocation();
        if (Now >= MovedAt + .6)
        {
            // Something still stands in the way: a step aside, by turns to the one side and to the other, each longer than the last, and on.
            if (FVector::Dist2D(P, MovedFrom) < 25.)
            {
                if (bAside) Path.RemoveAt(0);
                const FVector On = (Frame.TransformPosition(Path[0]) - P).GetSafeNormal2D();
                ++Asides;
                const double Wide = 190. * FMath::Min(Asides, 4) * (Asides % 2 ? 1. : -1.);
                Path.Insert(Frame.InverseTransformPosition(P - On * 50. + FVector(-On.Y, On.X, 0.) * Wide), 0);
                bAside = true;
            }
            MovedFrom = P;
            MovedAt = Now;
        }
        const FVector To = Frame.TransformPosition(Path[0]);
        Ped.Goal = To;
        Ped.Phase = 0.f;
        Ped.GetCharacterMovement()->MaxWalkSpeed = 250.f;
        const bool bLast = Path.Num() == 1;
        if (FVector::Dist2D(P, To) < 75.)
        {
            if (!bLast) { Path.RemoveAt(0); bAside = false; return; }
            DoorAt = Now;
            Taxi.PlayCue(TEXT("car_door_open"), .65f);
            Ped.Goal = P;
            Ped.Phase = 1.f;
        }
        else if (Now > Since + 14.)
        {
            Hero->Feedback(TEXT("Passenger: I can't get to your door!"), 3.f);
            if (++Tries > 1) return Free(TEXT("no way to the door"));
            Go(EStage::Waves);
        }
        return;
    }

    const double T = Now - DoorAt;
    if (Taxi.GetSpeedKmh() > Leaving)
    {
        // He drives on with the door open: who has no foot in the car yet stays where they are, the others hurry.
        if (T < Opens) { Taxi.SetDoorOpening(1.f, 0.f); return Go(EStage::Waves); }
        DoorAt -= 2. * GetWorld()->GetDeltaSeconds();
    }
    Taxi.SetDoorOpening(1.f, T < Opens ? T / Opens : T < Sits ? 1. : FMath::Max(0., 1. - (T - Sits) / (Shuts - Sits)));
    if (T < Opens)
    {
        Ped.SetActorRotation(FRotator(0., FMath::FixedTurn(Ped.GetActorRotation().Yaw, Taxi.GetActorRotation().Yaw - 68., 400. * GetWorld()->GetDeltaSeconds()), 0.));
        return;
    }
    if (!Ped.IsHidden())
    {
        Guest.Make(Taxi, *Taxi.ModelRoot, Taxi.ModelId, Ped);       // without a seat there, they are only gone
        Ped.SetActorEnableCollision(false);
        Ped.GetCharacterMovement()->DisableMovement();
        Ped.SetActorHiddenInGame(true);
    }
    Guest.Pose(float((T - Opens) / (Sits - Opens)));
    if (T < Shuts) return;
    Taxi.SetDoorOpening(1.f, 0.f);
    Taxi.PlayCue(TEXT("car_door_close"), .65f);
    if (!Choose(Taxi.GetActorLocation())) return Free(TEXT("nowhere to go"));
    Pace = Taxi.GetSpeedKmh();
    PaceAt = Now;
    Bumps = 0;
    bAfraid = false;
    Go(EStage::Rides);
    Ends = Now + Given;
    PalmAction::Sound(&Taxi, Voice(Ped, TEXT("greet_m"), TEXT("greet_f")), .7f);
    UE_LOG(LogPalmFare, Display, TEXT("PALM_FARE to %s in %.0f s for %.0f dollars"), *Place, Given, Price);
}

// A place at the kerb of some street, a few blocks away. It goes by the way round the blocks, not as the crow flies.
bool UPalmFare::Choose(const FVector& From)
{
    const PalmMapBeach::FLane* Best = nullptr;
    int32 Seen = 0;
    for (const PalmMapBeach::FLane& L : PalmMapBeach::Lanes)
    {
        const FVector2D A(double(L.az) * 100., double(L.ax) * 100.), B(double(L.bz) * 100., double(L.bx) * 100.), Mid = (A + B) * .5;
        const double Far = FVector2D::Distance(Mid, FVector2D(From));
        if (L.exit || L.entry || FVector2D::Distance(A, B) < 3500. || Far < 25000. || Far > 70000.) continue;      // the ways out of town are walled off
        if (FMath::RandHelper(++Seen) == 0) Best = &L;      // each of them with the same chance
    }
    if (!Best) return false;
    const FVector A(double(Best->az) * 100., double(Best->ax) * 100., From.Z), B(double(Best->bz) * 100., double(Best->bx) * 100., From.Z);
    const FVector Way = (B - A).GetSafeNormal2D();
    Stop = PalmAction::Floor(GetWorld(), FMath::Lerp(A, B, FMath::FRandRange(.35, .65)) + FVector(-Way.Y, Way.X, 0.) * 120., 0.f);
    Place = PalmMapBeachMM::PlaceName(Stop);
    const double Metres = (FMath::Abs(Stop.X - From.X) + FMath::Abs(Stop.Y - From.Y)) / 100.;
    Given = float(16. + Metres / 10.);
    Price = float(12. + .06 * Metres);
    return true;
}

int32 UPalmFare::Pays() const
{
    const float Left = float(Ends - GetWorld()->GetTimeSeconds()) / FMath::Max(Given, 1.f);
    const float Share = (Left > 0.f ? 1.f + .5f * Left : FMath::Max(.3f, 1.f + 1.5f * Left)) * (1.f + .1f * FMath::Min(Row, 5));
    return FMath::Max(3, FMath::RoundToInt(Price * Share) - 4 * Bumps);
}

void UPalmFare::Ride(APalmPed& Ped)
{
    const double Now = GetWorld()->GetTimeSeconds();
    APalmVehicle& Taxi = *Car;
    const float Kmh = Taxi.GetSpeedKmh();
    Ped.SetActorLocation(Taxi.GetActorLocation(), false, nullptr, ETeleportType::TeleportPhysics);
    if (Now >= PaceAt + .1)
    {
        if (Pace - Kmh > 22.f)          // no brake does that
        {
            ++Bumps;
            Hero->Feedback(TEXT("Passenger: Careful!"), 2.f);
            PalmAction::Sound(&Taxi, Voice(Ped, TEXT("ped_scream_m"), TEXT("ped_scream_f")), .3f);
        }
        Pace = Kmh;
        PaceAt = Now;
    }
    if (bAfraid != (Hero->GetWantedLevel() > 0))        // once he has shaken them off, the ride goes on
    {
        bAfraid = !bAfraid;
        Hero->Feedback(bAfraid ? TEXT("Passenger: Police? Let me out!") : TEXT("Passenger: They are gone. Go on!"), 3.f);
        if (bAfraid) PalmAction::Sound(&Taxi, Voice(Ped, TEXT("ped_scream_m"), TEXT("ped_scream_f")), .4f);
    }
    const bool bThere = FVector::Dist2D(Taxi.GetActorLocation(), Stop) < There;
    if (Kmh <= Standing && (bThere || bAfraid)) Arrive(bThere);
}

// The ride is over. They pay if this is the place, and get out.
void UPalmFare::Arrive(bool bThere)
{
    const double Now = GetWorld()->GetTimeSeconds();
    const bool bLate = Now > Ends;
    Paid = bThere && !bAfraid ? Pays() : 0;
    Go(EStage::Leaves);
    if (Paid == 0)
    {
        Row = 0;
        if (!bAfraid && !Hero->IsDead()) Hero->Feedback(TEXT("Passenger: But this isn't the place!"), 3.f);
    }
    else
    {
        Row = bLate ? 0 : Row + 1;
        const FString Said = FString::Format(*PalmText::T(bLate ? TEXT("Late, but here.  +${0}") : Row > 1 ? TEXT("On time!  +${0}  ·  {1} in a row") : TEXT("On time!  +${0}")), {Paid, Row});
        Hero->Earn(Paid);
        PalmAction::Sound(Car.Get(), TEXT("cash"), .7f);
        Hero->Feedback(Said, 4.f);
        PalmClips::Mark(TEXT("fare"), 6.f);         // the passenger gets out and walks away
    }
    UE_LOG(LogPalmFare, Display, TEXT("PALM_FARE paid=%d late=%d bumps=%d row=%d left=%.1f"), Paid, bLate ? 1 : 0, Bumps, Row, Ends - Now);
}

void UPalmFare::Leave(APalmPed& Ped)
{
    const double Now = GetWorld()->GetTimeSeconds();
    APalmVehicle& Taxi = *Car;
    if (DoorAt < 0.)
    {
        Kerb = StandsAt(Ped);
        const bool bHis = Taxi.IsBoarding() ? FVector::Dist2D(Kerb, Taxi.ExitCapsule) < 90.
            : !Taxi.GetDriverCharacter() && FVector::Dist2D(Hero->GetActorLocation(), Taxi.ExitCapsule) < 90.;
        if (bHis && Now < Since + 5.) return;       // he gets out there himself just now, or stands there still
        DoorAt = Now;
        Path.Reset();
        bOther = !Kerb.Equals(DoorPlace(90.), 1.);
        if (bOther) Guest.Gone();           // no room beside that door: they are seen again where there is some
        else
        {
            Taxi.PlayCue(TEXT("car_door_open"), .65f);
            Guest.StandAt(Kerb, Taxi.GetActorRotation().Yaw + 80.);
        }
    }
    const double T = Now - DoorAt;
    if (!bOther) Taxi.SetDoorOpening(1.f, T < Opens ? T / Opens : T < Sits ? 1. : FMath::Max(0., 1. - (T - Sits) / (Shuts - Sits)));
    if (T < Opens) return;
    if (T < Sits && Guest.IsThere() && Taxi.GetSpeedKmh() <= Leaving)       // or he drives on already, and they stay behind
    {
        Guest.Pose(float(1. - (T - Opens) / (Sits - Opens)));
        const FVector Here = DoorPlace(90.);        // it may still roll: they get out where its door is now
        if (FMath::Abs(Here.Z - Kerb.Z) < 40. && Taxi.DoorIsClear(&Ped, Here)) Kerb = Here;
        return;
    }
    if (Ped.IsHidden())
    {
        Out(Ped);
        if (bOther)
        {
            Path.Add(Ped.Home);
            WayRound(Path, FTransform::Identity, Ped, nullptr);
        }
    }
    if (T < Shuts && !bOther) return;       // on the other side there is no door to wait for
    if (Path.Num() > 1 && T < 14.)          // from the side of the traffic: first round the car, to the pavement
    {
        Ped.Goal = Path[0];
        Ped.Phase = 0.f;
        Ped.GetCharacterMovement()->MaxWalkSpeed = 220.f;
        if (FVector::Dist2D(Ped.GetActorLocation(), Path[0]) < 75.) Path.RemoveAt(0);
        return;
    }
    if (bOther) Ped.Goal = Ped.Home;
    else
    {
        Taxi.SetDoorOpening(1.f, 0.f);
        Taxi.PlayCue(TEXT("car_door_close"), .65f);
    }
    Free(Paid > 0 ? TEXT("paid") : TEXT("ran away"));
}

void UPalmFare::Tick(float Dt)
{
    Super::Tick(Dt);
    UWorld* World = GetWorld();
    static bool bRead = false;
    if (!bRead)
    {
        bRead = true;
        int32 Go3 = 0;
        if (FParse::Value(FCommandLine::Get(), TEXT("-PalmFare="), Go3)) CVarFare->Set(Go3, ECVF_SetByCommandline);
    }
    if (!World || World->IsPaused() || !PalmMapBeachMM::On(World)) return;
    const double Now = World->GetTimeSeconds();
    const APlayerController* PC = World->GetFirstPlayerController();
    APalmVehicle* Taxi = PC ? Cast<APalmVehicle>(PC->GetPawn()) : nullptr;
    AGulfCharacter* Him = Taxi ? Cast<AGulfCharacter>(Taxi->GetDriverCharacter()) : nullptr;
    const bool bDrives = Him && !Him->IsDead() && !Taxi->IsBoarding() && Taxi->GetVehicleKind() == EPalmVehicleKind::Car && !Taxi->GetDisplayName().Contains(TEXT("Police"));

    if (Stage == EStage::None)
    {
        if (!bDrives || CVarFare.GetValueOnGameThread() == 0 || Him->GetWantedLevel() > 0) { Next = FMath::Max(Next, Now + 12.); return; }
        if (Now < Next || Now < LookAt || Taxi->GetSpeedKmh() < 10.f) return;       // nobody waves at a parked car
        LookAt = Now + .5;
        Hero = Him;
        Car = Taxi;
        Look(*Taxi);
        return;
    }

    APalmPed* Ped = Who.Get();
    if (!Ped || !Car.IsValid() || !IsValid(Hero)) return Free(TEXT("somebody is gone"));
    if (!Ped->IsAvailable()) return Free(TEXT("they are down"));
    if (Stage != EStage::Leaves && (!bDrives || Taxi != Car.Get()))
    {
        // With somebody in it: he may brake and get out in one go, and where they wanted to go that is a ride like any other.
        if (Stage != EStage::Rides) return Free(TEXT("he left the car"));
        Arrive(!Hero->IsDead() && FVector::Dist2D(Car->GetActorLocation(), Stop) < There);
    }
    if (Stage == EStage::Waves || (Stage == EStage::Comes && DoorAt < 0.))
    {
        if (Ped->FleeLeft > 0.f) return Free(TEXT("they ran away"));
        if (Him->GetWantedLevel() > 0) return Free(TEXT("the police are after him"));
    }
    switch (Stage)
    {
        case EStage::Waves: Wave(*Ped, Dt); break;
        case EStage::Comes: Come(*Ped); break;
        case EStage::Rides: Ride(*Ped); break;
        case EStage::Leaves: Leave(*Ped); break;
        default: break;
    }
}

bool UPalmFare::Mark(FVector& At, bool& bPerson) const
{
    if (Stage == EStage::None || Stage == EStage::Leaves || (Stage == EStage::Rides && bAfraid)) return false;
    bPerson = Stage != EStage::Rides;
    if (bPerson && !Who.IsValid()) return false;
    At = bPerson ? Who->GetActorLocation() : Stop;
    return true;
}

bool UPalmFare::Riding(FString& OutPlace, float& OutLeft, int32& OutPay) const
{
    if (Stage != EStage::Rides || bAfraid) return false;
    OutPlace = Place;
    OutLeft = float(Ends - GetWorld()->GetTimeSeconds());
    OutPay = Pays();
    return true;
}
