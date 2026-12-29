#include "PalmDrivers.h"
#include "GulfCharacter.h"
#include "PalmAction.h"
#include "PalmClips.h"
#include "PalmController.h"
#include "PalmFare.h"
#include "PalmMapBeachTraffic.h"
#include "PalmPed.h"
#include "PalmRoster.h"
#include "PalmVehicle.h"

#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/IConsoleManager.h"

THIRD_PARTY_INCLUDES_START
#include "ph/TrafficJunctions.h"
THIRD_PARTY_INCLUDES_END

DEFINE_LOG_CATEGORY_STATIC(LogPalmDrivers, Log, All);

namespace
{
TAutoConsoleVariable<int32> CVarDrivers(TEXT("palm.Drivers"), 5,
    TEXT("How many of the cars nearest to the camera have somebody at the wheel, who runs from a gun and when he takes the car. 0: all seats are empty"));

TAutoConsoleVariable<int32> CVarQuarrel(TEXT("palm.Drivers.Quarrel"), 2,
    TEXT("1: when he drives into a car of the traffic its driver gets out, looks at the dent, has a word with him and drives on. 2: and bends down to the dent, comes to his window, and some have more to say than others. 0: they stay in the car, as before."));

TAutoConsoleVariable<int32> CVarDriversFirst(TEXT("palm.Drivers.First"), 1,
    TEXT("1: a car among the three nearest to the camera with nobody at the wheel gets the driver of the farthest, if they are all taken, and a car behind the camera counts as farther off. 0: its seat stays empty until one of the others has gone, as before."));

constexpr double Nearby = 3200., Leaves = 4200.;        // cm from the camera: from here on there is somebody in the seat, and from there on nobody any more
constexpr double GunReaches = 1900., BangReaches = 2300.;
constexpr float Opens = .28f, OnFeet = 1.15f, Shuts = 1.75f;     // seconds after the hand is on the door
constexpr int32 MostLeft = 3;                           // cars that stand about after a bang: with more of them the street is shut

constexpr double Bends = 2.4;                           // seconds they look at the dent, bent down to it

bool IsMan(const APalmPed& Ped) { return Ped.GetRosterIndex() < 40; }

const USkinnedAsset* LooksOf(const APalmPed& Ped)
{
    TInlineComponentArray<USkeletalMeshComponent*> Meshes(&Ped);
    for (const USkeletalMeshComponent* Mesh : Meshes)
        if (Mesh->GetFName() == TEXT("ResidentOutfit")) return Mesh->GetSkeletalMeshAsset();
    return nullptr;
}

FAutoConsoleCommandWithWorldAndArgs CmdDriversTry(TEXT("palm.Drivers.Try"), TEXT("palm.Drivers.Try take|other|gun|crash: the nearest driver's car stands still, and he stands at the driver's door, at the other one or before it, or is in his car behind it"),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World) { if (UPalmDrivers* D = UPalmDrivers::Of(World)) D->Try(A.Num() ? A[0] : FString()); }));
}

void UPalmDrivers::Deinitialize()
{
    Drivers.Reset();
    Away.Reset();
    Super::Deinitialize();
}

void UPalmDrivers::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const APalmController* const PC = Cast<APalmController>(GetWorld()->GetFirstPlayerController());
    AGulfCharacter* const Hero = PC ? PC->GetHero() : nullptr;
    if (!Hero || !PC->PlayerCameraManager) return;
    const double Now = GetWorld()->GetTimeSeconds();
    const FVector Was = Eye;
    Eye = PC->PlayerCameraManager->GetCameraLocation();
    const bool bCut = FVector::DistSquared(Eye, Was) > FMath::Square(1000.);        // another camera: nobody sees them come
    View = PC->PlayerCameraManager->GetCameraRotation().Vector();

    for (int32 I = Drivers.Num() - 1; I >= 0; --I)
        if (!Step(Drivers[I], Now))
        {
            Release(Drivers[I]);
            Drivers[I].Body.Gone();
            Drivers.RemoveAt(I);
        }
    if (Away.Num() > 0) Home(Now);
    if (Now >= AimAt)
    {
        AimAt = Now + .1;
        Aim(*Hero, .1f, Now);
    }
    if (Now >= LookAt || bCut)
    {
        LookAt = Now + .15;
        for (int32 I = bCut ? 3 : 1; I > 0; --I) Seat(CVarDrivers.GetValueOnGameThread());
    }
    if (!Asked.IsEmpty() && (Now > AskedUntil || Show(*Hero))) Asked.Reset();
}

// The nearest cars get a driver, one car at a time: a new body costs half a millisecond.
void UPalmDrivers::Seat(int32 Most)
{
    struct FNear { APalmVehicle* Car; double Far; };
    TArray<FNear, TInlineAllocator<24>> Near;
    const bool bFirst = CVarDriversFirst.GetValueOnGameThread() != 0;
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(GetWorld()))
    {
        APalmVehicle* const Car = Each.Get();
        if (!Car || Car->Kind != EPalmVehicleKind::Car || Car->Driver || Car->IsBoarding() || Car->IsHidden()) continue;
        const bool bHas = Drivers.ContainsByPredicate([Car](const FDriver& D) { return D.Car.Get() == Car && D.Stage == EStage::Sits; });      // a blow takes it out of the traffic for a while
        if (!bHas && !(Car->bPatrolUnit ? Car->bResponding && Car->GetSpeedKmh() > 10.f : Car->IsInTraffic())) continue;
        double Far = FVector::Dist(Car->GetActorLocation(), Eye) * (Car->ModelId == TEXT("Cabana") ? .5 : 1.);     // no roof: one sees from afar whether somebody sits in it
        if (bFirst && FVector::DotProduct(Car->GetActorLocation() - Eye, View) < 0.) Far *= 1.5;
        if (Far < Leaves) Near.Add({Car, Far});
    }
    Near.Sort([](const FNear& A, const FNear& B) { return A.Far < B.Far; });

    int32 Sitting = 0, Last = Most - 1;
    const APalmVehicle* Spare = nullptr;        // the farthest that has a driver, if by now there are nearer ones enough; no officer, and nobody who has a gun pointed at him
    for (int32 I = Drivers.Num() - 1; I >= 0; --I)
    {
        FDriver& D = Drivers[I];
        if (D.Stage != EStage::Sits || D.bStays || D.bQuarrels) continue;
        const int32 Row = Near.IndexOfByPredicate([&D](const FNear& Each) { return Each.Car == D.Car.Get(); });
        if (Row != INDEX_NONE && Row < Most + 2 && Most > 0)
        {
            ++Sitting;
            if (Row > Last && !D.bLaw && D.Aimed <= 0.f && D.AfraidUntil < GetWorld()->GetTimeSeconds()) { Last = Row; Spare = Near[Row].Car; }
            continue;
        }
        D.Body.Gone();
        Drivers.RemoveAt(I);
    }
    const bool bFull = Sitting >= Most;
    if (bFull && (!bFirst || !Spare)) return;
    for (const FNear& Each : MakeArrayView(Near).Left(bFull ? 3 : Near.Num()))
    {
        if (Each.Far > Nearby) return;
        if (Drivers.ContainsByPredicate([&Each](const FDriver& D) { return D.Car.Get() == Each.Car; })) continue;
        // Anybody's looks who is not to be seen beside it. The same car has the same driver, as long as they are about.
        APalmPed* Best = nullptr;
        uint32 Least = MAX_uint32;
        const EPalmRole Role = Each.Car->ModelId == TEXT("SwatTruck") ? EPalmRole::Swat : Each.Car->bPatrolUnit || Each.Car->ModelId == TEXT("PoliceCruiser") ? EPalmRole::Officer : EPalmRole::Resident;
        for (const TWeakObjectPtr<ACharacter>& One : UPalmRoster::People(GetWorld()))
        {
            APalmPed* const Ped = Cast<APalmPed>(One.Get());
            if (!Ped || Ped->GetRole() != Role || FVector::DistSquared(Ped->GetActorLocation(), Eye) < FMath::Square(2500.)
                || Drivers.ContainsByPredicate([Ped](const FDriver& D) { return D.Who.Get() == Ped; })) continue;
            const uint32 Order = HashCombineFast(GetTypeHash(Each.Car->GetFName()), GetTypeHash(Ped->GetRosterIndex()));
            if (Order < Least) { Least = Order; Best = Ped; }
        }
        if (!Best) continue;
        FDriver D;
        if (!D.Body.Make(*Each.Car, *Each.Car->ModelRoot, Each.Car->ModelId, *Best, true)) continue;       // no seat in this one
        if (const int32 From = bFull ? Drivers.IndexOfByPredicate([Spare](const FDriver& Other) { return Other.Car.Get() == Spare; }) : INDEX_NONE; From != INDEX_NONE)
        {
            Drivers[From].Body.Gone();
            Drivers.RemoveAt(From);
        }
        D.Car = Each.Car;
        D.Who = Best;
        D.bLaw = Role != EPalmRole::Resident;
        UE_LOG(LogPalmDrivers, Verbose, TEXT("PALM_DRIVERS %s has who=%d at the wheel, %.0f cm away%s"), *Each.Car->GetDisplayName(), Best->GetRosterIndex(), Each.Far, bFull ? TEXT(", and the farthest has none any more") : TEXT(""));
        Drivers.Add(MoveTemp(D));
        return;
    }
}

// A gun that points at the car for a moment: they stop, and get out as soon as it stands.
void UPalmDrivers::Aim(AGulfCharacter& Hero, float Passed, double Now)
{
    const APlayerController* const PC = Cast<APlayerController>(Hero.GetController());
    const bool bAims = PC && !Hero.IsDead() && Hero.GetEquippedSlot() > 0 && Hero.IsAiming();
    FVector From;
    FRotator Way;
    if (bAims) PC->GetPlayerViewPoint(From, Way);
    const FDriver* Before = nullptr;        // the nearest one of a row: the others behind it are not meant
    double Least = MAX_dbl;
    for (const FDriver& D : Drivers)
    {
        const APalmVehicle* const Car = D.Car.Get();
        if (!bAims || D.Stage != EStage::Sits || !Car || D.bLaw || FVector::DistSquared2D(Car->GetActorLocation(), Hero.GetActorLocation()) > FMath::Square(GunReaches)) continue;
        const FTransform Frame(Car->GetActorRotation(), Car->GetActorLocation());
        const FVector A = Frame.InverseTransformPosition(From), B = Frame.InverseTransformPosition(From + Way.Vector() * (GunReaches + 700.)), Half = Car->Dimensions * .5;
        const double Far = FVector::DistSquared(Car->GetActorLocation(), From);
        if (Far >= Least || !FMath::LineBoxIntersection(FBox(-Half, Half + FVector(0., 0., 15.)), A, B, B - A)
            || GetWorld()->LineTraceTestByObjectType(From, Car->GetActorLocation() + FVector(0., 0., 40.), FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(SCENE_QUERY_STAT(PalmDriversAim), false, &Hero))) continue;
        Least = Far;
        Before = &D;
    }
    for (FDriver& D : Drivers)
    {
        APalmVehicle* const Car = D.Car.Get();
        if (D.Stage != EStage::Sits || !Car || D.bLaw) continue;
        D.Aimed = &D == Before ? D.Aimed + Passed : FMath::Min(D.Aimed + Passed, 0.f);         // below zero: they are driving off, gun or no gun
        if (D.Aimed < .35f) continue;
        if (D.AfraidUntil < Now) UE_LOG(LogPalmDrivers, Display, TEXT("PALM_DRIVERS a gun at %s, %.0f km/h"), *Car->GetDisplayName(), Car->GetSpeedKmh());
        D.AfraidUntil = Now + 4.;
        D.From = Hero.GetActorLocation();
        Car->HaltUntil = FMath::Max(Car->HaltUntil, Now + 4.);
    }
}

int32 UPalmDrivers::LeftBehind() const
{
    int32 Cars = 0;
    for (const FDriver& D : Drivers) Cars += D.Stage != EStage::Sits;
    return Cars;
}

float UPalmDrivers::LeftBy(const APalmVehicle& Car) const
{
    for (const FDriver& D : Drivers)
        if (D.Car.Get() == &Car && !D.bQuarrels && (D.Stage == EStage::GetsOut || D.Stage == EStage::Gone)) return D.Side;
    return 0.f;
}

void UPalmDrivers::Frighten(const APalmVehicle& Car, const FVector& Danger)
{
    const double Now = GetWorld()->GetTimeSeconds();
    if (LeftBehind() >= MostLeft || FVector::DistSquared2D(Car.GetActorLocation(), Danger) > FMath::Square(BangReaches)) return;
    for (FDriver& D : Drivers)
        if (D.Car.Get() == &Car && D.Stage == EStage::Sits && !D.bLaw && Now > D.MindsAt)
        {
            D.MindsAt = Now + 5.;       // not at every shot of a burst
            if (FMath::FRand() > .6f) continue;
            D.AfraidUntil = Now + FMath::FRandRange(3.f, 5.f);
            D.TriesUntil = Now + FMath::FRandRange(.6f, 2.2f);
            D.From = Danger;
        }
}

bool UPalmDrivers::IsSeen(const AActor& What) const
{
    return IsSeen(What.GetActorLocation(), &What);
}

bool UPalmDrivers::IsSeen(const FVector& Place, const AActor* What) const
{
    const FVector To = Place - Eye;
    if (To.SizeSquared() > FMath::Square(12000.) || FVector::DotProduct(To.GetSafeNormal(), View) < .35) return false;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmDriversSeen), false, What);
    return !GetWorld()->LineTraceTestByObjectType(Eye, Place + FVector(0., 0., 60.), FCollisionObjectQueryParams(ECC_WorldStatic), Query);
}

// Who stands beside the car once the driver is out: one of the passers-by nobody sees just now, if possible the one with these looks.
APalmPed* UPalmDrivers::StandIn(const APalmPed* Same) const
{
    const USkinnedAsset* const Looks = Same ? LooksOf(*Same) : nullptr;
    APalmPed* Best = nullptr;
    double Most = -1.;
    for (const TWeakObjectPtr<ACharacter>& One : UPalmRoster::People(GetWorld()))
    {
        APalmPed* const Ped = Cast<APalmPed>(One.Get());
        if (!Ped || Ped->GetRole() != EPalmRole::Resident || !Ped->MayAsk()) continue;
        const double Far = FVector::Dist(Ped->GetActorLocation(), Eye);
        if (Far < 1500. || (IsSeen(*Ped) && !(Ped == Same && Far > 5000.))) continue;       // rather one less far off than another face in the seat
        const double Good = FMath::Min(Far, 50000.) + (Ped == Same ? 200000. : Looks && LooksOf(*Ped) == Looks ? 100000. : 0.);
        if (Good > Most) { Most = Good; Best = Ped; }
    }
    return Best;
}

bool UPalmDrivers::GetOut(FDriver& D, float Side, const FVector& From, const TCHAR* Why)
{
    APalmVehicle& Car = *D.Car;
    if (D.bLaw) return false;
    APalmPed* const Ped = StandIn(D.Who.Get());
    FVector Place = FVector::ZeroVector;
    float Which = 0.f;
    const bool bTaken = Car.Driver || Car.IsBoarding();
    if (!Ped || !Car.SelectDoor(Ped, Side, Place, Which) || (bTaken && Which != Side)) return false;       // the other door is in his hand
    if (!D.Body.Make(Car, *Car.ModelRoot, Car.ModelId, *Ped, true)) return false;
    D.Body.StandAt(Place, Car.GetActorRotation().Yaw + Which * 80.);
    D.Body.Pose(1.f);
    D.WasAt = Ped->GetActorLocation();
    D.WasHome = Ped->Home;
    D.WasAlong = Ped->Along;
    D.Health = Ped->Stamina;
    D.bOut = false;
    D.Who = Ped;
    D.Side = Which;
    D.Stands = Place;
    D.From = From;
    D.Stage = EStage::GetsOut;
    D.Since = GetWorld()->GetTimeSeconds();
    Ped->bAsked = true;                 // nobody else needs them meanwhile
    Car.PlayCue(TEXT("car_door_open"), .65f);
    const AGulfCharacter* const Hero = Ped->Player.Get();
    D.bAngry = bTaken && Hero && Hero->GetEquippedSlot() == 0 && Hero->GetWantedLevel() == 0 && FMath::FRand() < .6f;
    if (!D.bAngry && !D.bQuarrels) PalmAction::Sound(&Car, IsMan(*Ped) ? TEXT("ped_scream_m") : TEXT("ped_scream_f"), .45f);
    PalmClips::Mark(TEXT("driver"), 5.f);
    UE_LOG(LogPalmDrivers, Display, TEXT("PALM_DRIVERS out of %s: %s who=%d door=%s t=%.2f"), *Car.GetDisplayName(), Why, Ped->GetRosterIndex(), Which < 0.f ? TEXT("left") : TEXT("right"), D.Since);
    return true;
}

namespace
{
// Keep the occupant at the wheel if the car or an open door would be
// in a live intersection. A rear impact can push a car past the stop
// line between first contact and the moment the driver reaches for it.
bool DoorInCrossing(const FVector& At, double Length)
{
    if (!PalmBeachTraffic::Active()) return false;
    const double Space = Length * .5 + 120.;
    for (int32 J = 0; J < ph::map::JunctionCount; ++J)
    {
        if (PalmBeachTraffic::IsBend(J)) continue;
        const double Limit = PalmBeachTraffic::Reach(J) + Space;
        if (FVector::DistSquared2D(PalmBeachTraffic::JunctionCentre(J), At) <= Limit * Limit)
            return true;
    }
    return false;
}
}

// False: there is nothing left to do about this car.
bool UPalmDrivers::Step(FDriver& D, double Now)
{
    APalmVehicle* const Car = D.Car.Get();
    APalmPed* const Ped = D.Who.Get();
    if (!Car || Car->IsHidden())        // a wreck by now, or somewhere else
    {
        if (Ped && D.Stage == EStage::GetsOut) Ped->bAsked = false;
        if (Car) Car->bDeserted = false;
        return false;       // Release looks after whoever stands beside it
    }
    const bool bTaken = Car->Driver || Car->IsBoarding();
    if (D.Stage == EStage::Sits)
    {
        if (Car->bPatrolUnit)       // once it has come to a stand they are out of it: FPalmPoliceNear puts them behind it
        {
            if (Car->bCrewOut) return false;        // one sees them get out: nobody else sits there
            if (Car->GetSpeedKmh() > 3.f) D.Since = Now;
            return Now - D.Since < 1.2;
        }
        if (bTaken)
        {
            if (D.bQuarrels) { D.Calm(); Car->bDeserted = false; }
            const APawn* const Him = GetWorld()->GetFirstPlayerController()->GetPawn();
            if (!D.bStays && GetOut(D, -Car->DoorSide, Him ? Him->GetActorLocation() : Car->GetActorLocation(), TEXT("he takes the car"))) return true;
            D.bStays = true;
            return Car->IsBoarding() && Car->GetBoardingProgress() < Car->ApproachFraction;
        }
        if (D.bStays) return false;
        const bool bGun = D.Aimed > 0.f;
        if (D.bGawks)
        {
            // Once it has stood at the kerb for a moment, and as soon as there is room for the door.
            if (Car->GetSpeedKmh() > 1.5f) D.StoodAt = Now;
            if (bGun || Now < D.AfraidUntil || Now > Car->CurbUntil) D.Calm();
            else if (Now > D.StoodAt + .7 && !GetOut(D, -1.f, Car->GetActorLocation(), TEXT("an accident"))) D.StoodAt = Now;
            return true;
        }
        if (D.bQuarrels)
        {
            // Once it stands. If something worse comes, or it rolls on, there is no more talk of it. Until then their foot stays on the brake: to halt would not
            // keep them from backing and going round him, which they are free to do two seconds after the blow.
            Car->bDeserted = true;
            if (Car->GetSpeedKmh() > 2.f) D.StoodAt = Now;
            if (bGun || Now < D.AfraidUntil || Now > D.CrashAt + 7. || DoorInCrossing(Car->GetActorLocation(), Car->Dimensions.X)) D.bQuarrels = Car->bDeserted = false;
            else
            {
                Car->HaltUntil = FMath::Max(Car->HaltUntil, Now + 1.);
                if (Now < D.StoodAt + .7) return true;
                const APlayerController* const PC = GetWorld()->GetFirstPlayerController();
                if (!GetOut(D, -1.f, PC && PC->GetPawn() ? PC->GetPawn()->GetActorLocation() : Car->GetActorLocation(), TEXT("a crash"))) D.bQuarrels = Car->bDeserted = false;
                return true;
            }
        }
        if (Now < D.AfraidUntil && (bGun || Now > D.TriesUntil) && Car->GetSpeedKmh() < 3.f)
        {
            if (!bGun && LeftBehind() >= MostLeft) { D.AfraidUntil = -1.; return true; }        // enough of them stand about already
            // At their own door, unless it is on that side: they run from it, and not into their own car.
            const FVector To = FTransform(Car->GetActorRotation(), Car->GetActorLocation()).InverseTransformPosition(D.From);
            const bool bThere = To.Y < 0. && FMath::Abs(To.X) < FMath::Max(400., -To.Y);
            if (!GetOut(D, bThere ? 1.f : -1.f, D.From, bGun ? TEXT("a gun") : TEXT("a bang")))
            {
                D.AfraidUntil = -1.;    // no room for the door, or nobody to be them: away by car, then, whatever he points at them
                D.Aimed = -8.f;
                Car->HaltUntil = -1.;
                Car->HurryUntil = Now + 12.;
            }
        }
        return true;
    }
    if (D.Stage == EStage::GetsOut)
    {
        const float T = float(Now - D.Since);
        const bool bHisDoor = bTaken && Car->DoorSide == D.Side;        // his hand is on it now
        Car->bDeserted = !bTaken;
        if (!bHisDoor) Car->SetDoorOpening(D.Side, T < Opens ? T / Opens : T < OnFeet ? 1.f : FMath::Max(0.f, 1.f - (T - OnFeet) / (Shuts - OnFeet)));
        if (T >= Opens && D.Body.IsThere()) D.Body.Pose(1.f - (T - Opens) / (OnFeet - Opens));
        if (T >= OnFeet && D.Body.IsThere())
        {
            D.Body.Gone();
            if (Ped && Ped->IsAvailable())
            {
                FVector Way = (D.Stands - D.From).GetSafeNormal2D(), Pavement = D.Stands;
                const bool bStreet = UPalmFare::Pavement(D.Stands, Way, Pavement);
                Ped->bAsked = false;
                Ped->Resettle(D.Stands, Way);
                Ped->ConsumeMovementInputVector();          // the last step of the walk they were on would end the gesture
                Ped->SetActorRotation(FRotator(0., Car->GetActorRotation().Yaw + D.Side * 80., 0.));       // as they came out
                if (bStreet) Ped->Home = Ped->Goal = Pavement;
                if (D.bQuarrels && !bTaken)
                {
                    Ped->bAsked = D.bOut = true;
                    Ped->Goal = D.Stands;
                    Ped->Phase = 1.f;
                }
                else if (D.bAngry)
                {
                    Ped->Phase = Ped->FacesFor = 2.6f;
                    Ped->Faces = Car->GetActorLocation();
                    Ped->Motion.Gesture(TEXT("Talk"));
                    PalmAction::Sound(Ped, IsMan(*Ped) ? TEXT("insult_m") : TEXT("insult_f"), .7f);
                }
                else
                {
                    Ped->Alarm(D.From);
                    // Along the street and over to the pavement, unless it comes from there: or they are left standing between the cars.
                    if (const FVector Aside = Pavement - D.Stands; bStreet && Ped->FleeLeft > 0.f && FVector::DotProduct(Aside, D.From - D.Stands) < Aside.SizeSquared2D() * .5)
                    {
                        Way = Way.GetSafeNormal2D();
                        const double Runs = Ped->FleeLeft * Ped->GetCharacterMovement()->MaxWalkSpeed;
                        Ped->Goal = Pavement + Way * (FVector::DotProduct(D.Stands - D.From, Way) < 0. ? -1. : 1.) * FMath::Min(Runs, 3500.);
                    }
                }
            }
            else if (Ped) Ped->bAsked = false;
        }
        if (T < Shuts) return true;
        if (!bHisDoor)
        {
            Car->SetDoorOpening(D.Side, 0.f);
            Car->PlayCue(TEXT("car_door_close"), .55f);
        }
        if (D.bOut && !bTaken)
        {
            D.Stage = EStage::Argues;
            D.Since = Now;
            D.NextWord = 0.;
            D.Words = 0;
            D.WalksUntil = 0.;
            return true;
        }
        D.Stage = EStage::Gone;
        return !bTaken;
    }
    if (D.Stage == EStage::Argues || D.Stage == EStage::Returns || D.Stage == EStage::GetsIn) return Quarrel(D, Now);
    // Left behind: it stands there until he takes it or nobody looks, and then it is one of the traffic again.
    if (bTaken || !Car->bDeserted) return false;
    if (FVector::DistSquared(Car->GetActorLocation(), Eye) < FMath::Square(Leaves * 1.5) || IsSeen(*Car)) return true;
    Car->bDeserted = false;
    return false;
}

void UPalmDrivers::Crashed(const APalmVehicle& Car, const APalmVehicle& His, float Kmh)
{
    const double Now = GetWorld()->GetTimeSeconds();
    const AGulfCharacter* const Hero = Cast<AGulfCharacter>(His.GetDriverCharacter());
    if (CVarQuarrel.GetValueOnGameThread() == 0 || !Hero || Hero->IsDead() || Hero->GetWantedLevel() > 0 || Kmh > 75.f || Now < QuarrelAt || LeftBehind() > 0) return;
    for (FDriver& D : Drivers)
    {
        if (D.Car.Get() != &Car || D.Stage != EStage::Sits || D.bLaw || D.bStays || D.bQuarrels || !D.Body.IsThere() || Now < D.AfraidUntil) continue;
        if (DoorInCrossing(Car.GetActorLocation(), Car.Dimensions.X))
        {
            // Preserve the impact, brief braking and traffic controller's
            // recovery. Skip only the optional roadside confrontation.
            UE_LOG(LogPalmDrivers, Display, TEXT("PALM_DRIVERS crossing car=%s keeps_seat=1 kmh=%.1f"), *Car.ModelId, Kmh);
            return;
        }
        QuarrelAt = Now + 25.;
        const FTransform Frame(FRotator(0., Car.GetActorRotation().Yaw, 0.), Car.GetActorLocation());
        const FVector Half = Car.Dimensions * .5, To = Frame.InverseTransformPosition(His.GetActorLocation());
        D.Dent = FVector(FMath::Clamp(To.X, -Half.X + 20., Half.X - 20.), FMath::Clamp(To.Y, -Half.Y, Half.Y), 0.);
        D.bQuarrels = true;
        D.CrashAt = D.StoodAt = Now;
        UE_LOG(LogPalmDrivers, Display, TEXT("PALM_DRIVERS crash: he ran into %s at %.0f km/h, dent at (%.0f,%.0f)"), *Car.GetDisplayName(), Kmh, D.Dent.X, D.Dent.Y);
        return;
    }
}

bool UPalmDrivers::Gawk(const APalmVehicle& Car, const FVector& What)
{
    const double Now = GetWorld()->GetTimeSeconds();
    if (LeftBehind() >= MostLeft) return false;
    for (FDriver& D : Drivers)
    {
        if (D.Car.Get() != &Car || D.Stage != EStage::Sits || D.bLaw || D.bStays || D.bQuarrels || !D.Body.IsThere() || Now < D.AfraidUntil) continue;
        D.bQuarrels = D.bGawks = true;
        D.Sight = What;
        D.StoodAt = Now;
        D.Dent = FVector(-Car.Dimensions.X * .5 - 80., 0., 0.);         // behind the tail of it, out of the way of the others
        return true;
    }
    return false;
}

// Whoever got out because he ran into them: a look at the dent, a word or three with him, back to the door, in, and off.
bool UPalmDrivers::Quarrel(FDriver& D, double Now)
{
    APalmVehicle& Car = *D.Car;
    APalmPed* const Ped = D.Who.Get();
    const APalmController* const PC = Cast<APalmController>(GetWorld()->GetFirstPlayerController());
    const AGulfCharacter* const Hero = PC ? PC->GetHero() : nullptr;
    const APawn* const Him = PC ? PC->GetPawn() : nullptr;
    const float Passed = GetWorld()->GetDeltaSeconds(), T = float(Now - D.Since);
    const bool bTaken = Car.Driver || Car.IsBoarding();
    const auto Leave = [&](const TCHAR* Why)        // the car stays where it is
    {
        UE_LOG(LogPalmDrivers, Display, TEXT("PALM_DRIVERS quarrel over: %s, %s"), *Car.GetDisplayName(), Why);
        Release(D);
        D.Body.Gone();
        D.Calm();
        if (!bTaken) Car.SetDoorOpening(D.Side, 0.f);
        D.Stage = EStage::Gone;
        return !bTaken;
    };
    if (!Ped || !Hero || !Him) return Leave(TEXT("nobody there"));

    if (D.Stage == EStage::GetsIn)
    {
        // As they got out, the other way round. From here on they are in the car, whatever happens: the one who stood in for them is out of the street already.
        if (bTaken && D.bOut) return Leave(TEXT("he takes the car"));
        if (bTaken)         // they sit in it, or nearly: like any driver whose car he takes
        {
            D.Calm();
            D.Stage = EStage::Sits;
            return true;
        }
        const float In = (T - Opens) / (OnFeet - Opens);
        Car.SetDoorOpening(D.Side, T < Opens ? T / Opens : T < OnFeet ? 1.f : FMath::Max(0.f, 1.f - (T - OnFeet) / (Shuts - OnFeet)));
        if (T < Opens)
        {
            Ped->SetActorRotation(FRotator(0., FMath::FixedTurn(Ped->GetActorRotation().Yaw, Car.GetActorRotation().Yaw - D.Side * 68., 400. * Passed), 0.));
            return true;
        }
        if (D.bOut)
        {
            if (!Ped->IsAvailable() || Ped->FleeLeft > 0.f || Ped->Stamina < D.Health || !D.Body.Make(Car, *Car.ModelRoot, Car.ModelId, *Ped, true)) return Leave(TEXT("no seat"));
            D.bOut = false;
            PutAway(*Ped);
            SendHome(*Ped, D.WasAt, D.WasHome, D.WasAlong);
        }
        D.Body.Pose(FMath::Clamp(In, 0.f, 1.f));
        if (T < Shuts) return true;
        Car.SetDoorOpening(D.Side, 0.f);
        Car.PlayCue(TEXT("car_door_close"), .55f);
        Car.bDeserted = false;
        if (D.bGawks) Car.CurbUntil = Now + 1.2;        // no hurry: out from the kerb as anybody does, when nobody comes
        else
        {
            Car.HaltUntil = Now + .6;
            Car.HurryUntil = Now + 5.;
        }
        D.Calm();
        D.Aimed = 0.f;
        D.AfraidUntil = -1.;
        D.Stage = EStage::Sits;
        UE_LOG(LogPalmDrivers, Display, TEXT("PALM_DRIVERS back in %s after %d words, t=%.2f"), *Car.GetDisplayName(), D.Words, Now);
        return true;
    }

    if (!Ped->IsAvailable() || Ped->FleeLeft > 0.f || Ped->Stamina < D.Health) return Leave(TEXT("they run"));
    if ((Hero->GetWantedLevel() > 0 && !D.bGawks) || (Hero->IsAiming() && Hero->GetEquippedSlot() > 0 && FVector::DistSquared2D(Hero->GetActorLocation(), Ped->GetActorLocation()) < FMath::Square(GunReaches)))
    {
        PalmAction::Sound(Ped, IsMan(*Ped) ? TEXT("ped_scream_m") : TEXT("ped_scream_f"), .45f);
        const FVector From = Him->GetActorLocation();
        Release(D);
        Ped->Alarm(From);
        return Leave(TEXT("he has a gun"));
    }
    const auto Word = [&](float Loud, bool bLast = false)
    {
        ++D.Words;
        Ped->Motion.Gesture(bLast ? TEXT("Wave") : TEXT("Talk"));
        PalmAction::Sound(Ped, IsMan(*Ped) ? TEXT("insult_m") : TEXT("insult_f"), Loud);
    };
    const FVector P = Ped->GetActorLocation();
    const auto Walk = [&](const FVector& To, float Pace, double Near)       // true: there
    {
        const bool bThere = FVector::DistSquared2D(P, To) < Near * Near;
        Ped->Goal = To;
        Ped->Phase = bThere ? 1.f : 0.f;
        Ped->GetCharacterMovement()->MaxWalkSpeed = Pace;
        return bThere;
    };
    const auto TurnTo = [&](const FVector& To)
    {
        Ped->Goal = P;
        Ped->Phase = 1.f;
        const FVector Way = (To - P).GetSafeNormal2D();
        if (!Way.IsNearlyZero()) Ped->SetActorRotation(FRotator(0., FMath::FixedTurn(Ped->GetActorRotation().Yaw, Way.Rotation().Yaw, 260. * Passed), 0.));
    };
    if (bTaken)
    {
        Release(D);
        Word(.8f);
        Ped->Phase = Ped->FacesFor = 2.6f;
        Ped->Faces = Car.GetActorLocation();
        return Leave(TEXT("he takes the car"));
    }
    const auto Between = [&P](const FVector& To, const FTransform& Of, const FVector& Size)      // a car stands in the way there
    {
        const FVector A = Of.InverseTransformPosition(FVector(P.X, P.Y, Of.GetLocation().Z)), B = Of.InverseTransformPosition(FVector(To.X, To.Y, Of.GetLocation().Z));
        const FVector Half(Size.X * .5 + 20., Size.Y * .5 + 20., 100.);
        return FMath::LineBoxIntersection(FBox(-Half, Half), A, B, B - A);
    };
    const FTransform Frame(FRotator(0., Car.GetActorRotation().Yaw, 0.), Car.GetActorLocation());
    const FVector Beside = Frame.TransformPosition(FVector(D.Dent.X, D.Side * (Car.Dimensions.Y * .5 + 85.), 0.));
    if (D.Stage == EStage::Argues && D.bGawks)
    {
        // Round the corner to the tail of the car. There they stand and look, throw up their hands, and in the end wave on who slows down beside them.
        if (D.NextWord <= 0.)
        {
            if (D.WalksUntil >= 0. && T < 4.f) { if (Walk(Beside, 190.f, 60.)) D.WalksUntil = -1.; return true; }
            D.WalksUntil = -1.;
            if (T < 7.f && !Walk(Frame.TransformPosition(D.Dent), 170.f, 55.)) return true;
            D.NextWord = Now + 1.5;
        }
        TurnTo(D.Sight);
        if (Now < D.NextWord) return true;
        if (D.Words < 2 + int32(GetTypeHash(Car.GetFName()) % 2))
        {
            Ped->Motion.Gesture(++D.Words == 1 ? TEXT("Talk") : TEXT("Wave"));
            D.NextWord = Now + 2.9;
            return true;
        }
        D.Stage = EStage::Returns;
        D.Since = Now;
        return true;
    }
    if (D.Stage == EStage::Argues)
    {
        const bool bHeLeaves = FVector::DistSquared2D(Him->GetActorLocation(), Car.GetActorLocation()) > FMath::Square(2300.);
        const bool bGoes = CVarQuarrel.GetValueOnGameThread() >= 2;
        const int32 Most = bHeLeaves ? 1 : bGoes ? 2 + int32(GetTypeHash(Car.GetFName()) % 3) : 3;
        if (D.NextWord <= 0.)           // to the dent first, and a look at it
        {
            if (D.Words == 0 && T < 3.5f && !bHeLeaves && FMath::Abs(D.Dent.X) > 90. && !Walk(Beside, 190.f, 85.)) return true;
            if (bGoes && !bHeLeaves && T < 4.5f && Ped->GetVelocity().SizeSquared2D() > 64.)       // the last step would end the gesture
            {
                TurnTo(Frame.TransformPosition(D.Dent * .6));
                return true;
            }
            D.NextWord = Now + (bHeLeaves ? .2 : bGoes ? Bends : 1.3);
        }
        // Only once they stand: a step ends a gesture.
        if (bGoes && D.Words == 0 && D.NextWord - Now > Bends - .7 && Ped->GetVelocity().SizeSquared2D() < FMath::Square(5.)) Ped->Motion.Gesture(TEXT("Pickup"));
        if (Now < D.NextWord && D.Words == 0) TurnTo(Frame.TransformPosition(D.Dent * .6));
        else if (D.WalksUntil <= 0.) TurnTo(Him->GetActorLocation());
        if (Now < D.NextWord) return true;
        // The first word from beside the dent, the others at his window, if he stands still and nothing is between.
        if (bGoes && !bHeLeaves && D.Words == 1 && D.WalksUntil >= 0.)
        {
            const APalmVehicle* const His = Cast<APalmVehicle>(Him);
            const FTransform Its(FRotator(0., Him->GetActorRotation().Yaw, 0.), Him->GetActorLocation());
            const FVector Window = His ? Its.TransformPosition(FVector(20., -(His->Dimensions.Y * .5 + 85.), 0.)) : P;
            const bool bMay = His && His->Kind == EPalmVehicleKind::Car && FMath::Abs(His->GetSpeedKmh()) < 4.f && FVector::DistSquared2D(P, Window) < 1000. * 1000.
                && (D.WalksUntil > 0. || (!Between(Window, Its, His->Dimensions) && !Between(Window, Frame, Car.Dimensions)));
            if (D.WalksUntil <= 0.) D.WalksUntil = Now + 5.;
            if (bMay && Now < D.WalksUntil && !Walk(Window, 190.f, 75.)) return true;
            D.WalksUntil = -1.;
            D.NextWord = Now + .35;
            return true;
        }
        if (D.Words < Most)
        {
            const bool bLast = bGoes && D.Words + 1 == Most;
            Word(D.Words == 0 ? .75f : .6f, bLast);
            D.NextWord = Now + (bHeLeaves ? 1.4 : 2.5);
            return true;
        }
        D.Stage = EStage::Returns;
        D.Since = Now;
        return true;
    }
    // Returns
    const double Off = FVector::Dist2D(P, D.Stands);
    const bool bRound = D.WalksUntil < 0. && Off > 230. && Between(D.Stands, Frame, Car.Dimensions);      // from his window: round the corner of their own car
    if (!Walk(bRound ? Beside : D.Stands, 210.f, bRound ? 30. : 70.) && T < (D.WalksUntil < 0. ? 9.f : 6.f)) return true;
    if (bRound && T < 9.f) return true;
    if (Off > 230.) return Leave(TEXT("no way back to the door"));
    Ped->Goal = P;
    Ped->Phase = 1.f;
    Car.PlayCue(TEXT("car_door_open"), .6f);
    D.Stage = EStage::GetsIn;
    D.Since = Now;
    return true;
}

// Whoever stood in for them is one of the street again.
void UPalmDrivers::Release(FDriver& D)
{
    if (!D.bOut) return;
    D.bOut = false;
    APalmPed* const Ped = D.Who.Get();
    if (!Ped) return;
    Ped->bAsked = Ped->bFollowing = false;
    if (Ped->IsAvailable() && Ped->FleeLeft <= 0.f) Ped->NextStop();
}

void UPalmDrivers::PutAway(APalmPed& Ped)
{
    Ped.bAsked = true;
    Ped.SetActorEnableCollision(false);
    Ped.GetCharacterMovement()->StopMovementImmediately();
    Ped.GetCharacterMovement()->DisableMovement();
    Ped.SetActorHiddenInGame(true);
}

void UPalmDrivers::Keep(APalmPed& Ped, bool bKeep)
{
    Ped.bAsked = bKeep;
}

void UPalmDrivers::SetDown(APalmPed& Ped, const FVector& At, double Yaw, const FVector& Along)
{
    Ped.bAsked = false;
    if (!Ped.IsAvailable()) return;
    FVector Way = Along, Pavement = At;
    const bool bStreet = UPalmFare::Pavement(At, Way, Pavement);
    Ped.Resettle(At, Way);
    Ped.ConsumeMovementInputVector();
    Ped.SetActorRotation(FRotator(0., Yaw, 0.));
    if (bStreet) Ped.Home = Pavement;
    Ped.NextStop();
    Ped.Phase = 0.f;
}

void UPalmDrivers::SendHome(APalmPed& Ped, const FVector& At, const FVector& Home, const FVector& Along)
{
    Away.Add({&Ped, At, Home, Along, GetWorld()->GetTimeSeconds()});
}

bool UPalmDrivers::Lead(APalmPed& Ped, const FVector& To, float Pace, double Near)
{
    const bool bThere = FVector::DistSquared2D(Ped.GetActorLocation(), To) < Near * Near;
    Ped.Goal = To;
    Ped.Phase = bThere ? 1.f : 0.f;
    Ped.GetCharacterMovement()->MaxWalkSpeed = Pace;
    return bThere;
}

void UPalmDrivers::FaceTo(APalmPed& Ped, const FVector& What, bool bWave)
{
    const FVector P = Ped.GetActorLocation(), Way = (What - P).GetSafeNormal2D();
    Ped.Goal = P;
    Ped.Phase = 1.f;
    if (!Way.IsNearlyZero()) Ped.SetActorRotation(FRotator(0., FMath::FixedTurn(Ped.GetActorRotation().Yaw, Way.Rotation().Yaw, 260. * Ped.GetWorld()->GetDeltaSeconds()), 0.));
    if (bWave) Ped.Motion.Gesture(TEXT("Wave"));
}

bool UPalmDrivers::IsCalm(const APalmPed& Ped)
{
    return Ped.IsAvailable() && Ped.FleeLeft <= 0.f && Ped.Recovery <= 0.f;
}

void UPalmDrivers::Seated(APalmPed& Ped)
{
    const FVector Place = Ped.Home, Along = Ped.Along;
    PutAway(Ped);
    SendHome(Ped, Place, Place, Along);
}

void UPalmDrivers::Home(double Now)
{
    for (int32 I = Away.Num() - 1; I >= 0; --I)
    {
        FAway& One = Away[I];
        APalmPed* const Ped = One.Who.Get();
        // Not before his eyes; but rather there, far off, than never.
        if (Ped && (FVector::DistSquared(One.At, Eye) < FMath::Square(1200.) || (IsSeen(One.At, Ped) && Now < One.Since + 60.))) continue;
        if (Ped)
        {
            Ped->SetActorHiddenInGame(false);
            Ped->SetActorEnableCollision(true);
            Ped->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
            Ped->bAsked = false;
            Ped->Resettle(One.At, One.Along);
            Ped->Home = One.Home;
            Ped->NextStop();
        }
        Away.RemoveAt(I);
    }
}

void UPalmDrivers::Try(const FString& What)
{
    Asked = What;
    AskedUntil = GetWorld()->GetTimeSeconds() + 20.;
}

bool UPalmDrivers::Show(AGulfCharacter& Hero)
{
    const bool bCrash = Asked == TEXT("crash");
    APlayerController* const PC = bCrash ? GetWorld()->GetFirstPlayerController() : Cast<APlayerController>(Hero.GetController());
    if (!PC) return false;
    APalmVehicle* const Ride = bCrash ? Cast<APalmVehicle>(PC->GetPawn()) : nullptr;
    if (bCrash && (!Ride || Ride->Kind != EPalmVehicleKind::Car || Ride->IsBoarding())) return false;
    const FDriver* Best = nullptr;
    for (const FDriver& D : Drivers)
        if (D.Stage == EStage::Sits && D.Car.IsValid() && !D.bLaw && (!Best || D.Car->GetSquaredDistanceTo(&Hero) < Best->Car->GetSquaredDistanceTo(&Hero))) Best = &D;
    if (!Best) return false;            // some car will come by
    APalmVehicle& Car = *Best->Car;
    const FTransform Frame(FRotator(0., Car.GetActorRotation().Yaw, 0.), Car.GetActorLocation());
    if (bCrash)
    {
        FVector Behind = Frame.TransformPosition(FVector(-2300., 0., 0.));
        FHitResult Floor;
        if (!Car.Surface(Behind, Floor) || FMath::Abs(Floor.ImpactPoint.Z - (Car.GetActorLocation().Z - Car.GroundOffset)) > 60.) return false;
        Behind.Z = Floor.ImpactPoint.Z + Ride->GroundOffset + 2.;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmDriversTry), false, Ride);
        Query.AddIgnoredActor(&Hero);
        const FVector Half = Ride->Hull->GetUnscaledBoxExtent();
        for (const double Ahead : {0., 700., 1300.})        // the car needs its way free, too
            if (GetWorld()->OverlapBlockingTestByChannel(Behind + Frame.GetUnitAxis(EAxis::X) * Ahead + FVector(0., 0., 12.), Frame.GetRotation(), ECC_Pawn, FCollisionShape::MakeBox(Half), Query)) return false;
        Ride->SetActorLocationAndRotation(Behind, Frame.GetRotation(), false, nullptr, ETeleportType::TeleportPhysics);
        Ride->Road.ResetMotion();
        Ride->Speed = Ride->Throttle = 0.f;
        QuarrelAt = 0.;
    }
    Car.HaltUntil = GetWorld()->GetTimeSeconds() + (bCrash ? 12. : 40.);
    Car.Road.ResetMotion();
    Car.Speed = Car.Throttle = 0.f;
    if (bCrash)
    {
        UE_LOG(LogPalmDrivers, Display, TEXT("PALM_DRIVERS try crash: %s at %s, he behind it at %s"), *Car.GetDisplayName(), *Car.GetActorLocation().ToCompactString(), *Ride->GetActorLocation().ToCompactString());
        return true;
    }
    const double Beside = Car.Dimensions.Y * .5 + 170.;
    const FVector At = PalmAction::Floor(GetWorld(), Frame.TransformPosition(Asked == TEXT("gun") ? FVector(620., 330., 0.) : FVector(-60., Asked == TEXT("other") ? Beside : -Beside, 0.)), 94.f, &Hero);
    const FRotator Facing = (Car.GetActorLocation() + FVector(0., 0., 40.) - (At + FVector(0., 0., 60.))).Rotation();
    Hero.SetActorLocationAndRotation(At, FRotator(0., Facing.Yaw, 0.), false, nullptr, ETeleportType::TeleportPhysics);
    PC->SetControlRotation(Facing);
    UE_LOG(LogPalmDrivers, Display, TEXT("PALM_DRIVERS try %s: %s at %s, he at %s"), *Asked, *Car.GetDisplayName(), *Car.GetActorLocation().ToCompactString(), *At.ToCompactString());
    return true;
}
