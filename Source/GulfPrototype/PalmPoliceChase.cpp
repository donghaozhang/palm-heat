// The police of the beach city chase him together. Who of them does what, and how each car is driven, is worked out in PalmChase.cpp, which knows nothing of the engine.
// Here are the cars for it, the streets they know, the places from which they come without anybody seeing it, and what one hears of it over the radio.
#include "PalmPoliceNear.h"
#include "GulfCharacter.h"
#include "PalmBelief.h"
#include "PalmChase.h"
#include "PalmCityState.h"
#include "PalmClips.h"
#include "PalmController.h"
#include "PalmPoliceCrew.h"
#include "PalmRoster.h"
#include "PalmText.h"
#include "PalmVehicle.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"

#include "PalmMapBeach_Lanes.inl"

namespace
{
int32 GPalmChase = 1, GPalmChaseTruck = 1, GPalmChaseRadio = 1, GPalmChaseCars = 0, GPalmChaseNear = 3;
FAutoConsoleVariableRef CVarPalmChase(TEXT("palm.Police.Chase"), GPalmChase,
    TEXT("0: the truck and one patrol car follow his track in a row (as before). 1: up to five patrol cars and the truck chase a car he drives together: some behind and beside him, some out of side streets, some shut the road ahead"));
FAutoConsoleVariableRef CVarPalmChaseTruck(TEXT("palm.Police.Chase.Truck"), GPalmChaseTruck,
    TEXT("0: the truck comes from two stars on and drives as before. 1: when he drives it comes from four stars on, and is driven as the patrol cars are"));
FAutoConsoleVariableRef CVarPalmChaseRadio(TEXT("palm.Police.Chase.Radio"), GPalmChaseRadio, TEXT("0: nothing is heard over the radio of the police cars that chase him"));
FAutoConsoleVariableRef CVarPalmChaseCars(TEXT("palm.Police.Chase.Cars"), GPalmChaseCars, TEXT("No more than so many cars chase him, the truck among them. 0: as many as his stars ask for: three, four, five, six"));
FAutoConsoleVariableRef CVarPalmChaseNear(TEXT("palm.Police.Chase.Near"), GPalmChaseNear, TEXT("Only so many of them, the nearest ones, throw light on the street and are heard"));

constexpr double ChaseEnds = 3.4;       // seconds after the last star
constexpr int32 ChaseMade = 9;          // so many cars are made for it in one city at most, those he has taken among them

struct FChaseWords { const TCHAR* Name; const TCHAR* Words; double Again; };
const FChaseWords ChaseWords[] = {      // in the order of FPalmChase::ENews
    { TEXT("begins"), TEXT("Radio: He is driving off. All units, after him!"), 40. },
    { TEXT("beside"), TEXT("Radio: I'm right beside him."), 25. },
    { TEXT("shove"), TEXT("Radio: I'm pushing him over!"), 14. },
    { TEXT("cut"), TEXT("Radio: I'll cut him off at the corner."), 16. },
    { TEXT("block"), TEXT("Radio: Shut the next crossing!"), 25. },
    { TEXT("through"), TEXT("Radio: He is through! Stay on him!"), 12. },
    { TEXT("boxed"), TEXT("Radio: We have him boxed in."), 30. },
    { TEXT("lost"), TEXT("Radio: Lost him. Look in the side streets."), 25. },
    { TEXT("foot"), TEXT("Radio: He is on foot. Shut the street!"), 25. } };
}

struct FPalmPoliceNear::FChase
{
    struct FCar
    {
        TWeakObjectPtr<APalmVehicle> Car;
        bool bOwn = false;              // made for this. The others are the patrol car and the truck that come for him on foot as well
        bool bTuned = false;
        double OffAt = -1.;             // its call is over, and it drives away then,
        double OffSince = -1.;          // or does so since then, and is taken off the street where nobody sees it
        float TopWas = 0.f, MotorWas = 0.f, BrakeWas = 0.f, GripWas = 0.f;
        double Away = 0.;               // from the camera
        bool bNear = true;              // one of the nearest
        FPalmChase::EPart Said = FPalmChase::EPart::None;
        double SaidDue = 0.;
        bool bSaidThere = false;
    };

    TWeakObjectPtr<UWorld> Of;
    TArray<FCar> Cars;                  // in the order of Plan.Units
    FPalmChase Plan;
    TArray<FPalmChase::FPlace> Spots;   // where the car with the number SpotsFor could come from, and which of them is looked at next
    int32 Spot = 0, SpotsFor = -1;
    double Last = -1., MarkedAt = -100., ThinkAt = 0., SpotsAt = 0., TellAt = 0., MakeAt = 0., OffAt = 0., ClearAt = 0., CalledAt = -100., SpokeAt = -100., SaidAt[UE_ARRAY_COUNT(ChaseWords)] = {};
    TArray<TWeakObjectPtr<APalmVehicle>> Made;      // all of its own, those he has taken among them
    int32 LastId = 0, Frames = 0;
    bool bRuns = false, bDrives = false;
    bool bFew = false;                  // the machine cannot keep up: four of them have to do
    double FewAt = -100.;
    uint64 Cycles = 0;                  // what it has cost since the last line about it, over so many Frames

    int32 Find(const APalmVehicle& V) const
    {
        for (int32 I = 0; I < Cars.Num(); ++I) if (Cars[I].Car.Get() == &V) return I;
        return -1;
    }
    bool Out(int32 I) const { return Cars[I].OffSince < 0. && Cars[I].OffAt < 0. && Plan.Units[I].bHere; }

    void Streets();
    APalmVehicle* Make(UWorld& World, const APlayerController* PC);
    int32 Add(APalmVehicle& V, bool bOwn);
    void Forget(int32 I);
    void Tune(int32 I);
    void Untune(int32 I);
    void Off(int32 I, double Now);
    void Back(int32 I, double Now);
    void Shelve(APalmVehicle& V) const;
    static void Mend(APalmVehicle& V);
    static void Set(APalmVehicle& V, const FVector& At, const FRotator& Facing, double Pace);
    bool Put(UWorld& World, const APlayerController& PC, int32 I, const FPalmChase::FPlace& Place, double Now);
    void Bring(UWorld& World, const APlayerController& PC, int32 Level, double Now);
    void Clear(UWorld& World, const APlayerController* PC, double Now);
    void See(UWorld& World, const APawn* Him);
    void Say(AGulfCharacter* Hero, double Now);
    void Tell(double Now);
    void Step(UWorld& World);
    void Block(UWorld& World, double Ahead);
    void Tail(UWorld& World, double Behind);
#if !UE_BUILD_SHIPPING
    static void Bump(UWorld& World, double Gap, double Pace);
#endif
    static double Behind(const APalmVehicle& V, double Most);
};

namespace { FPalmPoliceNear::FChase GPalmPoliceChase; }

#if !UE_BUILD_SHIPPING
static FAutoConsoleCommandWithWorldAndArgs CmdPalmChaseTry(TEXT("palm.Police.Chase.Try"), TEXT("Only while a script tests the game (-PalmPlaytest=). palm.Police.Chase.Try block M: two police cars stand across his road, M metres ahead of him, at once and in plain sight. palm.Police.Chase.Try tail M: one is M metres behind him, as fast as he is. palm.Police.Chase.Try bump M KMH: while he gets in or out, the nearest empty car runs into the back of his from M metres off"),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        if (!World || Args.Num() == 0 || !FCString::Strifind(FCommandLine::Get(), TEXT("-PalmPlaytest="))) return;
        if (Args[0] == TEXT("block")) GPalmPoliceChase.Block(*World, Args.Num() > 1 ? FCString::Atod(*Args[1]) * 100. : 10000.);
        if (Args[0] == TEXT("bump")) GPalmPoliceChase.Bump(*World, Args.Num() > 1 ? FCString::Atod(*Args[1]) * 100. : 100., Args.Num() > 2 ? FCString::Atod(*Args[2]) / .036 : 1250.);
        if (Args[0] == TEXT("tail")) GPalmPoliceChase.Tail(*World, Args.Num() > 1 ? FCString::Atod(*Args[1]) * 100. : 1500.);
    }));
#endif

// ---------------------------------------------------------------- the streets and the cars

void FPalmPoliceNear::FChase::Streets()
{
    // From the table of the city's lanes. X there is what the engine calls Y, and it is in metres.
    TArray<FPalmChase::FLane>& Lanes = Plan.Streets.Lanes;
    Lanes.Reset();
    Plan.Streets.Crosses.Reset();
    for (const PalmMapBeach::FLane& L : PalmMapBeach::Lanes)
    {
        FPalmChase::FLane& N = Lanes.AddDefaulted_GetRef();
        N.A = FVector2D(L.az, L.ax) * 100.;
        N.B = FVector2D(L.bz, L.bx) * 100.;
        N.Long = FMath::Max(FVector2D::Distance(N.A, N.B), 1.);
        N.Way = (N.B - N.A) / N.Long;
        for (int32 K = 0; K < FMath::Min(L.nextCount, 4); ++K) N.Next[K] = L.next[K];
        N.Back = L.uturn;
        N.To = L.junctionB;
        N.bLeaves = L.exit;
        N.Right = FMath::Min(double(L.kerbRoom) * 100., 235.);
        N.Left = 110.;
    }
    for (int32 I = 0; I < Lanes.Num(); ++I)
    {
        // As far as the kerb on the other side.
        if (Lanes[I].Back == I || !Lanes.IsValidIndex(Lanes[I].Back)) { Lanes[I].Back = -1; continue; }
        double Along = 0., Aside = 0.;
        Plan.Streets.Where(Lanes[I].Back, Lanes[I].A, Along, Aside);
        Lanes[I].Left = FMath::Abs(Aside) + Lanes[Lanes[I].Back].Right;
    }
    for (const PalmMapBeach::FJunction& J : PalmMapBeach::Junctions) Plan.Streets.Crosses.Add({ FVector2D(J.z, J.x) * 100., double(J.reach) * 100. });
    for (FPalmChase::FLane& L : Lanes) if (!Plan.Streets.Crosses.IsValidIndex(L.To)) L.To = -1;
}

APalmVehicle* FPalmPoliceNear::FChase::Make(UWorld& World, const APlayerController* PC)
{
    Made.RemoveAll([](const TWeakObjectPtr<APalmVehicle>& Each) { return !Each.IsValid(); });
    const double Began = FPlatformTime::Seconds();
    if (Made.Num() >= ChaseMade)
    {
        // That is enough of them. One that he has taken and left somewhere is fetched back when nobody sees it.
        const APawn* const Him = PC ? PC->GetPawn() : nullptr;
        for (const TWeakObjectPtr<APalmVehicle>& Each : Made)
        {
            APalmVehicle& V = *Each;
            if (!Him || Find(V) >= 0 || V.Driver || V.IsBoarding() || V.Walker.IsValid() || FVector::DistSquared2D(V.GetActorLocation(), Him->GetActorLocation()) < FMath::Square(12000.)
                || (!V.IsHidden() && SeenAt(World, *PC, V, V.GetActorLocation(), float(V.GetActorRotation().Yaw)))) continue;
            UE_LOG(LogTemp, Display, TEXT("PALM_CHASE fetched back unit=%s at=(%.0f,%.0f) t=%.2f"), *V.GetName(), V.GetActorLocation().X, V.GetActorLocation().Y, World.GetTimeSeconds());
            Shelve(V);
            return &V;
        }
        return nullptr;
    }
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    APalmVehicle* const V = World.SpawnActor<APalmVehicle>(APalmVehicle::StaticClass(), FVector(32000. + 1400. * Made.Num(), 29200., -3000.), FRotator::ZeroRotator, Params);
    if (!V) return nullptr;
    if (!V->Configure(TEXT("PoliceCruiser"))) { V->Destroy(); return nullptr; }
    Made.Add(V);
    Shelve(*V);
    PalmCity::Did(TEXT("police car made"));
    UE_LOG(LogTemp, Display, TEXT("PALM_CHASE made unit=%s many=%d ms=%.1f t=%.2f"), *V->GetName(), Made.Num(), (FPlatformTime::Seconds() - Began) * 1000., World.GetTimeSeconds());
    return V;
}

void FPalmPoliceNear::FChase::Shelve(APalmVehicle& V) const
{
    // Deep under the street, beside the shelf of the traffic: there he finds no car to get into.
    V.SetActorTickEnabled(false);
    V.SetActorEnableCollision(false);
    V.SetActorHiddenInGame(true);
    V.Route.Reset();
    V.NextStop = 0;
    V.bPatrolUnit = V.bResponding = V.bBrake = false;
    V.Road.ResetMotion();
    V.Speed = V.VerticalSpeed = V.Throttle = V.Steering = 0.f;
    const int32 Slot = FMath::Max(0, Made.IndexOfByPredicate([&V](const TWeakObjectPtr<APalmVehicle>& Each) { return Each.Get() == &V; }));
    V.SetActorLocationAndRotation(FVector(32000. + 1400. * Slot, 29200., -3000.), FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);
    Mend(V);
}

// The next time it is another car of theirs: no dents, whole windows and wheels, shut doors.
void FPalmPoliceNear::FChase::Mend(APalmVehicle& V)
{
    if (V.GetBodyDamage() <= 0.f && V.GetGlassDamage() <= 0.f && V.GetWheelDamage() <= 0.f) return;
    for (APalmVehicle::FDamageZone& Zone : V.DamageZones) Zone = APalmVehicle::FDamageZone();
    for (APalmVehicle::FRoadWheel& Wheel : V.RoadWheels) Wheel.Damage = 0.f;
    for (const float Side : { -1.f, 1.f }) V.SetDoorOpening(Side, 0.f);
    if (V.bDamageMaterialsReady) V.UpdateDamageMaterials();
    V.Road.MotorAcceleration = V.BaseMotorAcceleration;
    V.Road.TyreGrip = V.BaseTyreGrip;
}

int32 FPalmPoliceNear::FChase::Add(APalmVehicle& V, bool bOwn)
{
    FCar& C = Cars.AddDefaulted_GetRef();
    C.Car = &V;
    C.bOwn = bOwn;
    FPalmChase::FUnit& U = Plan.Units.AddDefaulted_GetRef();
    U.Id = ++LastId;
    U.bHeavy = V.ModelId == TEXT("SwatTruck");
    U.Nerve = FMath::Frac(.35 + U.Id * .37);        // each of them is driven by somebody else
    const FVector Half = V.Hull->GetUnscaledBoxExtent();
    U.Half = FVector2D(Half.X, Half.Y);
    U.Axles = V.Road.FrontAxle + V.Road.RearAxle;
    U.Lock = V.Road.SteeringLock;
    return Cars.Num() - 1;
}

void FPalmPoliceNear::FChase::Forget(int32 I)
{
    Untune(I);
    if (Plan.Units[I].Id == SpotsFor) { Spots.Reset(); SpotsFor = -1; }
    Cars.RemoveAt(I);
    Plan.Units.RemoveAt(I);
}

void FPalmPoliceNear::FChase::Tune(int32 I)
{
    FCar& C = Cars[I];
    FPalmChase::FUnit& U = Plan.Units[I];
    APalmVehicle& V = *C.Car;
    if (!U.bHeavy)              // the truck has got what it needs when it was called (TryPut)
    {
        if (!C.bTuned)
        {
            C.TopWas = V.Road.TopSpeed;
            C.MotorWas = V.BaseMotorAcceleration;
            C.BrakeWas = V.Road.BrakeDeceleration;
            C.GripWas = V.BaseTyreGrip;
            C.bTuned = true;
            V.Road.BrakeDeceleration = FMath::Max(C.BrakeWas, 1300.f);
            V.BaseTyreGrip = FMath::Max(C.GripWas, 950.f);
            V.Road.TyreGrip = V.BaseTyreGrip * (1.f - .38f * V.GetWheelDamage());
        }
        double Motor = 0., Top = 0.;
        FPalmChase::Engine(U, Motor, Top);
        V.BaseMotorAcceleration = float(Motor);
        V.Road.MotorAcceleration = float(Motor) * V.GetPowerFactor();
        V.Road.TopSpeed = float(Top);
    }
    U.Top = V.Road.TopSpeed;
    U.Brakes = V.Road.BrakeDeceleration;
    U.Grip = V.Road.TyreGrip;
}

void FPalmPoliceNear::FChase::Untune(int32 I)
{
    FCar& C = Cars[I];
    APalmVehicle* const V = C.Car.Get();
    if (V)
    {
        V->bBrake = false;
        if (C.bTuned)
        {
            V->Road.TopSpeed = C.TopWas;
            V->BaseMotorAcceleration = C.MotorWas;
            V->Road.MotorAcceleration = C.MotorWas * V->GetPowerFactor();
            V->Road.BrakeDeceleration = C.BrakeWas;
            V->BaseTyreGrip = C.GripWas;
            V->Road.TyreGrip = C.GripWas * (1.f - .38f * V->GetWheelDamage());
        }
    }
    C.bTuned = false;
}

void FPalmPoliceNear::FChase::Off(int32 I, double Now)
{
    FCar& C = Cars[I];
    Untune(I);
    Plan.Gone(Plan.Units[I]);
    C.OffSince = Now;
    C.OffAt = -1.;
    if (APalmVehicle* const V = C.Car.Get(); V && !V->IsHidden())
    {
        DriveOff(*V);
        UE_LOG(LogTemp, Display, TEXT("PALM_CHASE leaves unit=%s id=%d at=(%.0f,%.0f) t=%.2f"), *V->GetName(), Plan.Units[I].Id, V->GetActorLocation().X, V->GetActorLocation().Y, Now);
    }
}

// It is on its way home, or about to go, and there he is again.
void FPalmPoliceNear::FChase::Back(int32 I, double Now)
{
    FCar& C = Cars[I];
    APalmVehicle& V = *C.Car;
    C.OffAt = C.OffSince = -1.;
    C.Said = FPalmChase::EPart::None;
    V.Route.Reset();
    V.NextStop = 0;
    V.bPatrolUnit = V.bResponding = true;
    V.SearchRemaining = 4.f;
    V.PoliceUpdate = 0.f;
    V.SetActorTickEnabled(true);
    const FVector Fwd = V.GetActorForwardVector().GetSafeNormal2D();
    FPalmChase::FPlace Here;
    Here.At = FVector2D(V.GetActorLocation());
    Here.Way = FVector2D(Fwd);
    Here.Pace = FMath::Max(0., V.Road.Velocity | Fwd);
    Plan.Put(Plan.Units[I], Here, Now);
    Tune(I);
    UE_LOG(LogTemp, Display, TEXT("PALM_CHASE back id=%d unit=%s at=(%.0f,%.0f) t=%.2f"), Plan.Units[I].Id, *V.GetName(), Here.At.X, Here.At.Y, Now);
}

// ---------------------------------------------------------------- from where they come

void FPalmPoliceNear::FChase::Set(APalmVehicle& V, const FVector& At, const FRotator& Facing, double Pace)
{
    V.SetActorLocationAndRotation(At, Facing, false, nullptr, ETeleportType::TeleportPhysics);
    V.Road.ResetMotion();
    V.Road.Velocity = Facing.Vector() * Pace;
    V.Speed = float(Pace);
    V.VerticalSpeed = V.Throttle = V.Steering = 0.f;
    V.bBrake = false;
    V.RoadWaypoint = FVector::ZeroVector;
    V.Route.Reset();
    V.NextStop = 0;
    FPalmPoliceCrew::Go(V);
    RoundOver(V);
    V.bPatrolUnit = V.bResponding = true;
    V.SearchRemaining = 4.f;
    V.PoliceUpdate = 0.f;
    V.SetActorEnableCollision(true);
    V.SetActorHiddenInGame(false);
    V.SetActorTickInterval(0.f);
    V.SetActorTickEnabled(true);
}

bool FPalmPoliceNear::FChase::Put(UWorld& World, const APlayerController& PC, int32 I, const FPalmChase::FPlace& Place, double Now)
{
    APalmVehicle& V = *Cars[I].Car;
    const double Road = PalmMapBeach::RoadSurfaceZCm;
    const FVector Way(Place.Way.X, Place.Way.Y, 0.), Side(-Way.Y, Way.X, 0.), Half = V.Hull->GetUnscaledBoxExtent();
    FVector At(Place.At.X, Place.At.Y, Road);
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(&World))
    {
        const APalmVehicle* const W = Each.Get();
        if (!W || W == &V || W->IsHidden()) continue;
        const FVector To = W->GetActorLocation() - At;
        if (FMath::Abs(To | Side) < 230. && FMath::Abs(To | Way) < 1100.) return false;
    }
    FHitResult Floor;
    if (!V.Surface(At, Floor) || FMath::Abs(Floor.ImpactPoint.Z - Road) > 60.) return false;
    At.Z = Floor.ImpactPoint.Z + double(V.GroundOffset) + 2.;
    const FRotator Facing(0., Way.Rotation().Yaw, 0.);
    if (SeenAt(World, PC, V, At, float(Facing.Yaw))) return false;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmPoliceChase), false, &V);
    if (World.OverlapBlockingTestByChannel(At + FVector(0., 0., 12.), Facing.Quaternion(), ECC_Pawn, FCollisionShape::MakeBox(Half), Query)) return false;
    const FVector Nose = At + Way * (Half.X + 60.) + FVector(0., 0., 12.);
    if (World.SweepTestByChannel(Nose, Nose + Way * 1200., Facing.Quaternion(), ECC_Pawn, FCollisionShape::MakeBox(FVector(40., Half.Y, Half.Z * .8)), Query)) return false;

    const FVector From = V.GetActorLocation();
    const bool bAgain = !V.IsHidden();
    Mend(V);
    Set(V, At, Facing, Place.Pace);
    FPalmChase::FUnit& U = Plan.Units[I];
    Plan.Put(U, Place, Now);
    U.ReadyAt = Now + 4.;
    Cars[I].OffSince = Cars[I].OffAt = -1.;
    Cars[I].Said = FPalmChase::EPart::None;
    Tune(I);
    PalmCity::Did(TEXT("police car put"));
    UE_LOG(LogTemp, Display, TEXT("PALM_CHASE put id=%d unit=%s as=%s at=(%.0f,%.0f) lane=%d due=%.1f his_due=%.1f dist=%.0f him=(%.0f,%.0f) pace=%.0f again=%d was=(%.0f,%.0f) t=%.2f cross=%d target_due=%.3f margin=%.3f"), U.Id, *V.GetName(), FPalmChase::Say(Place.Part),
        At.X, At.Y, Place.Lane, Place.Due, FMath::Min(Plan.HisSoon, 99.), FVector2D::Distance(Place.At, Plan.Him.At), Plan.Him.At.X, Plan.Him.At.Y, Plan.Him.Goes.Size(), bAgain ? 1 : 0, From.X, From.Y, Now,
        Plan.BlockCross, Plan.TimeToBlock(Now), Plan.TimeToBlock(Now) - Place.Due);
    return true;
}

void FPalmPoliceNear::FChase::Bring(UWorld& World, const APlayerController& PC, int32 Level, double Now)
{
    // How many of its own cars there should be: the patrol car and the truck count as well, and from four stars on there is a place kept for the truck.
    int32 Own = 0, Others = 0, Far = -1;
    bool bTruck = false;
    for (int32 I = 0; I < Cars.Num(); ++I)
    {
        if (!Out(I)) continue;
        if (Cars[I].bOwn)
        {
            ++Own;
            // When the frame budget or the heat drops, retire a spare
            // trailing car before dissolving a roadblock in view.
            const auto& U = Plan.Units[I];
            if (Far < 0 || (U.AtCrossing() != Plan.Units[Far].AtCrossing()
                ? !U.AtCrossing() : U.Gap > Plan.Units[Far].Gap)) Far = I;
        }
        else { ++Others; bTruck |= Plan.Units[I].bHeavy; }
    }
    int32 Most = 0;
    if (bDrives)
    {
        const float Late = PalmCity::Now(&World).Late;
        if (Now > FewAt + 8. && (bFew ? Late < .15f : Late > .6f)) { bFew = !bFew; FewAt = Now; }      // no car leaves and comes back with every hitch
        Most = FMath::Min(FPalmChase::Wanted(Level), GPalmChaseCars > 0 ? GPalmChaseCars : bFew ? 4 : 99);
        Most -= Others + (Level >= 4 && !bTruck && GPalmChaseTruck != 0 ? 1 : 0);
    }
    else Most = FMath::Max(Own, FMath::Clamp(Level - 2, 0, 3));     // on foot the truck and the patrol car are there already; whoever is on the way comes
    if (Own > Most && Far >= 0 && Now >= OffAt)
    {
        OffAt = Now + 1.5;
        Off(Far, Now);
        return;
    }

    if (Now >= SpotsAt)
    {
        SpotsAt = Now + .2;
        Spots.Reset();
        Spot = 0;
        int32 Who = -1;
        if (Own < Most)
        {
            // Somebody who is only just leaving, one that waits to be sent for, a new one.
            for (int32 I = 0; I < Cars.Num(); ++I)
                if (Cars[I].bOwn && !Out(I) && Cars[I].Car.IsValid() && !Cars[I].Car->IsHidden() && FVector2D::DistSquared(FVector2D(Cars[I].Car->GetActorLocation()), Plan.Him.At) < FMath::Square(12000.)) { Back(I, Now); return; }
            for (int32 I = 0; I < Cars.Num() && Who < 0; ++I) if (Cars[I].bOwn && !Plan.Units[I].bHere && Cars[I].Car.IsValid() && Cars[I].Car->IsHidden()) Who = I;
            if (Who < 0 && Now >= MakeAt)
            {
                MakeAt = Now + 1.;
                if (APalmVehicle* const V = Make(World, &PC)) Who = Add(*V, true);
            }
        }
        else
        {
            // One that is of no use where it is, if nobody sees it go.
            double Least = 6500.;
            for (int32 I = 0; I < Cars.Num(); ++I)
            {
                const FPalmChase::FUnit& U = Plan.Units[I];
                if (!Out(I) || !U.Available(Now) || Cars[I].Car->bCrewOut || Cars[I].Car->Walker.IsValid()) continue;
                const double Away = FVector2D::Distance(U.At, Plan.Him.At);
                if (Away > Least) { Least = Away; Who = I; }
            }
        }
        if (Who >= 0)
        {
            SpotsFor = Plan.Units[Who].Id;
            Plan.Places(Plan.Units[Who], Now, Spots);
        }
    }
    if (Spot >= Spots.Num()) return;
    const int32 Who = Plan.Units.IndexOfByPredicate([this](const FPalmChase::FUnit& U) { return U.Id == SpotsFor; });
    if (Who < 0 || !Cars[Who].Car.IsValid() || !Plan.Units[Who].Available(Now))
    {
        Spots.Reset();
        return;
    }
    // Candidates persist for several frames. A look behind or a turn
    // can reveal the original vehicle, even if it was hidden when queued.
    const APalmVehicle* Source = Cars[Who].Car.Get();
    if (!Source->IsHidden() && (!Out(Who) || Source->Driver || Source->IsBoarding() ||
        Source->bCrewOut || Source->Walker.IsValid() ||
        FVector2D::DistSquared(Plan.Units[Who].At, Plan.Him.At) < FMath::Square(6500.) ||
        SeenAt(World,PC,*Source,Source->GetActorLocation(),float(Source->GetActorRotation().Yaw))))
    {
        Spots.Reset();
        return;
    }
    for (int32 Tries = 0; Tries < 2 && Spot < Spots.Num(); ++Tries, ++Spot)
    {
        const FPalmChase::FPlace& Candidate = Spots[Spot];
        if (Candidate.Part == FPalmChase::EPart::Block && Candidate.Cross != Plan.BlockCross) continue;
        if (Candidate.Part == FPalmChase::EPart::Cut && Candidate.Cross != Plan.HisCross) continue;
        if ((Candidate.Part == FPalmChase::EPart::Cut || Candidate.Part == FPalmChase::EPart::Block) &&
            (!Plan.Him.bDrives || Plan.Him.bLost)) continue;
        if (Put(World, PC, Who, Candidate, Now)) { Spots.Reset(); Spot = 0; SpotsAt = Now + .2; break; }
    }
}

void FPalmPoliceNear::FChase::Clear(UWorld& World, const APlayerController* PC, double Now)
{
    if (Now < ClearAt || !PC) return;
    ClearAt = Now + .5;
    const APawn* const Him = PC->GetPawn();
    for (int32 I = Cars.Num() - 1; I >= 0; --I)
    {
        FCar& C = Cars[I];
        APalmVehicle* const V = C.Car.Get();
        if (!V || C.OffSince < 0. || V->IsHidden()) continue;
        if (!Him || V->Walker.IsValid() || V->bCrewOut || Now - C.OffSince < 2. || FVector::Dist2D(V->GetActorLocation(), Him->GetActorLocation()) < 3500.
            || SeenAt(World, *PC, *V, V->GetActorLocation(), float(V->GetActorRotation().Yaw))) continue;
        UE_LOG(LogTemp, Display, TEXT("PALM_CHASE gone unit=%s id=%d at=(%.0f,%.0f) body=%.2f t=%.2f"), *V->GetName(), Plan.Units[I].Id, V->GetActorLocation().X, V->GetActorLocation().Y, V->GetBodyDamage(), Now);
        Shelve(*V);
        C.OffSince = -1.;
    }
}

double FPalmPoliceNear::FChase::Behind(const APalmVehicle& V, double Most)
{
    const FVector Here = V.GetActorLocation(), Fwd = V.GetActorForwardVector().GetSafeNormal2D(), Half = V.Hull->GetUnscaledBoxExtent();
    const FVector From = Here - Fwd * (Half.X - 30.) + FVector(0., 0., 20.);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmPoliceChaseBack), false, &V);
    FHitResult Hit;
    if (!V.GetWorld()->SweepSingleByChannel(Hit, From, From - Fwd * (Most + 30.), Fwd.ToOrientationQuat(), ECC_Pawn, FCollisionShape::MakeBox(FVector(25., Half.Y + 10., Half.Z * .6)), Query)) return Most;
    return FMath::Max(0., double(Hit.Distance) - 30.);
}

// ---------------------------------------------------------------- each frame

void FPalmPoliceNear::FChase::See(UWorld& World, const APawn* Him)
{
    const double Road = PalmMapBeach::RoadSurfaceZCm;
    const auto Near = [this](const FVector2D& At, double Within)
    {
        if (FVector2D::DistSquared(At, Plan.Him.At) < FMath::Square(3500.)) return true;
        for (int32 I = 0; I < Cars.Num(); ++I) if (Out(I) && FVector2D::DistSquared(At, Plan.Units[I].At) < FMath::Square(Within)) return true;
        return false;
    };
    Plan.Things.Reset();
    // As long as they look for him elsewhere, his car is one that stands or drives there like any other: they do not run into it, and more than that they do not know.
    const APawn* const Known = Plan.Him.bLost && Plan.Him.bSpread ? nullptr : Him;
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(&World))
    {
        const APalmVehicle* const W = Each.Get();
        if (!W || W == Known || !W->IsRoadVehicle()) continue;
        const bool bWreck = W->IsHidden() && Wreck(*W);
        const FVector At = W->GetActorLocation();
        if ((W->IsHidden() && !bWreck) || FMath::Abs(At.Z - Road) > 400. || !Near(FVector2D(At), 9000.)) continue;
        FPalmChase::FThing& T = Plan.Things.AddDefaulted_GetRef();
        const FVector Fwd = W->GetActorForwardVector().GetSafeNormal2D(), Half = W->Hull->GetUnscaledBoxExtent();
        T.At = FVector2D(At);
        T.Way = FVector2D(Fwd);
        T.Goes = bWreck ? FVector2D::ZeroVector : FVector2D(W->Road.Velocity);
        T.Half = FVector2D(Half);
        const int32 I = Find(*W);
        T.Id = I >= 0 ? Plan.Units[I].Id : 100000 + int32(W->GetUniqueID() & 0xfffffff);
        T.Kind = bWreck ? FPalmChase::FThing::Wall : W->bPatrolUnit ? FPalmChase::FThing::Police : FPalmChase::FThing::Car;
    }
    for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(&World))
    {
        const ACharacter* const Man = Each.Get();
        if (!Man || Man == Known || Man->IsHidden()) continue;
        const FVector At = Man->GetActorLocation();
        if (FMath::Abs(At.Z - Road) > 300. || !Near(FVector2D(At), 5000.)) continue;
        FPalmChase::FThing& T = Plan.Things.AddDefaulted_GetRef();
        T.At = FVector2D(At);
        T.Goes = FVector2D(Man->GetVelocity());
        T.Half = FVector2D(35., 35.);
        T.Id = 100000 + int32(Man->GetUniqueID() & 0xfffffff);
        T.Kind = FPalmChase::FThing::Man;
    }
}

void FPalmPoliceNear::FChase::Say(AGulfCharacter* Hero, double Now)
{
    for (const FPalmChase::ENews What : Plan.News)
    {
        const int32 K = int32(What);
        const FChaseWords& Its = ChaseWords[K];
        const bool bShove = What == FPalmChase::ENews::Shove, bThrough = What == FPalmChase::ENews::Through;
        if ((bShove || bThrough) && Now - MarkedAt > 15.) { MarkedAt = Now; PalmClips::Mark(bShove ? TEXT("police-shove") : TEXT("police-block"), 5.f); }
        // In Chinese only what the table of words has.
        const bool bSays = Hero && GPalmChaseRadio != 0 && Now - SpokeAt > 5. && (SaidAt[K] <= 0. || Now - SaidAt[K] > Its.Again) && !(PalmText::Chinese() && PalmText::T(Its.Words) == Its.Words);
        UE_LOG(LogTemp, Display, TEXT("PALM_CHASE news=%s said=%d him=(%.0f,%.0f) pace=%.0f t=%.2f"), Its.Name, bSays ? 1 : 0, Plan.Him.At.X, Plan.Him.At.Y, Plan.Him.Goes.Size(), Now);
        if (!bSays) continue;
        SpokeAt = SaidAt[K] = Now;
        Hero->Feedback(Its.Words, 2.4f);
    }
    Plan.News.Reset();
}

void FPalmPoliceNear::FChase::Tell(double Now)
{
    // Who has got which part and how long it will take, and whether it gets there.
    for (int32 I = 0; I < Cars.Num(); ++I)
    {
        if (!Out(I)) continue;
        FCar& C = Cars[I];
        const FPalmChase::FUnit& U = Plan.Units[I];
        if (C.Said != U.Part)
        {
            C.Said = U.Part;
            FPalmBelief::Note(*Of.Get(), FPalmChase::Say(U.Part), U.Id);
            C.SaidDue = U.Due;
            C.bSaidThere = false;
            UE_LOG(LogTemp, Display, TEXT("PALM_CHASE part id=%d %s due=%.1f his_due=%.1f at=(%.0f,%.0f) gap=%.0f pace=%.0f t=%.2f"), U.Id, FPalmChase::Say(U.Part), U.Due, FMath::Min(Plan.HisSoon, 99.), U.At.X, U.At.Y, FMath::Min(U.Gap, 99999.), U.Goes.Size(), Now);
        }
        else if (U.bThere && !C.bSaidThere && Now - U.Since > .2)
        {
            C.bSaidThere = true;
            UE_LOG(LogTemp, Display, TEXT("PALM_CHASE there id=%d %s after=%.1f said=%.1f his_due=%.1f at=(%.0f,%.0f) gap=%.0f t=%.2f"), U.Id, FPalmChase::Say(U.Part), Now - U.Since, C.SaidDue, FMath::Min(Plan.HisSoon, 99.), U.At.X, U.At.Y, FMath::Min(U.Gap, 99999.), Now);
        }
    }
    if (Now < TellAt && Now > TellAt - 2.) return;
    TellAt = Now + 1.;
    FString Each;
    for (int32 I = 0; I < Cars.Num(); ++I)
    {
        if (!Out(I)) continue;
        const FPalmChase::FUnit& U = Plan.Units[I];
        Each += FString::Printf(TEXT(" | %d%s %s%s%s gap=%.0f pace=%.0f/%.0f aside=%.0f/%.0f due=%.1f"), U.Id, U.bHeavy ? TEXT("t") : Cars[I].bOwn ? TEXT("") : TEXT("p"), FPalmChase::Say(U.Part), U.bOn ? TEXT("") : TEXT("*"),
            U.About != FPalmChase::FUnit::None ? TEXT("~") : Now < U.BackUntil ? TEXT("<") : U.bStuck ? TEXT("!") : TEXT(""), FMath::Min(U.Gap, 99999.), U.Goes | U.Way, U.Pace, U.D, U.Held, U.Due);
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_CHASE now stars=%d drives=%d lost=%d him=(%.0f,%.0f) pace=%.0f lane=%d aside=%.0f cross=%d soon=%.1f block=%d%s ms=%.3f t=%.2f"), Plan.Him.Level, Plan.Him.bDrives ? 1 : 0, Plan.Him.bLost ? 1 : 0,
        Plan.Him.At.X, Plan.Him.At.Y, Plan.Him.Goes.Size(), Plan.HisLane, Plan.HisAside, Plan.HisCross, FMath::Min(Plan.HisSoon, 99.), Plan.BlockCross, *Each, FPlatformTime::ToMilliseconds64(Cycles) / FMath::Max(Frames, 1), Now);
    Cycles = 0;
    Frames = 0;
}

void FPalmPoliceNear::FChase::Step(UWorld& World)
{
    if (Of.Get() != &World) { *this = FChase(); Of = &World; }
    if (GPalmChase == 0 && Cars.Num() == 0) return;
    const double Now = World.GetTimeSeconds();
    if (Now <= Last) return;            // the pause
    Last = Now;

    const APalmController* const PC = Cast<APalmController>(World.GetFirstPlayerController());
    AGulfCharacter* const Hero = PC ? PC->GetHero() : nullptr;
    const APawn* const Pawn = PC ? PC->GetPawn() : nullptr;
    const bool bMay = GPalmChase != 0 && LawOn();
    const int32 Level = bMay && Hero && Pawn && !Hero->IsDead() ? Hero->GetWantedLevel() : 0;
    if (Level >= 2) CalledAt = Now;
    if (!bMay || Now - CalledAt >= ChaseEnds)
    {
        if (bRuns)
        {
            int32 Stand = 0;
            for (int32 I = Cars.Num() - 1; I >= 0; --I)
            {
                if (!Cars[I].bOwn || !Cars[I].Car.IsValid()) { Forget(I); continue; }       // the patrol car and the truck see to it themselves
                if (!Out(I)) continue;
                // Those that stand drive away one after the other.
                if (FMath::Abs(Cars[I].Car->Speed) > 100.f) { Off(I, Now); continue; }
                Untune(I);
                Plan.Gone(Plan.Units[I]);
                Cars[I].Car->bResponding = false;
                Cars[I].OffAt = Now + .8 + 1.7 * Stand++;
            }
            Spots.Reset();
            UE_LOG(LogTemp, Display, TEXT("PALM_CHASE over t=%.2f"), Now);
        }
        bRuns = false;
        for (int32 I = Cars.Num() - 1; I >= 0; --I)
        {
            const APalmVehicle* const V = Cars[I].Car.Get();
            if (!V || V->Driver || V->IsBoarding()) Forget(I);       // he has taken it
            else if (Cars[I].OffAt >= 0. && Now >= Cars[I].OffAt && !V->Walker.IsValid()) Off(I, Now);
        }
        Clear(World, PC, Now);
        return;
    }
    if (!bRuns)
    {
        bRuns = true;
        if (Plan.Streets.Lanes.Num() == 0) Streets();
        Plan.RoomBehind = [this](const FPalmChase::FUnit& U, double Most)
        {
            const int32 I = Plan.Units.IndexOfByPredicate([&U](const FPalmChase::FUnit& X) { return &X == &U; });
            const APalmVehicle* const V = I >= 0 ? Cars[I].Car.Get() : nullptr;
            return V && MayBack() ? Behind(*V, Most) : 0.;
        };
        ThinkAt = SpotsAt = 0.;
        Plan.Him.bDrives = Plan.Him.bLost = false;
        for (int32 I = 0; I < Cars.Num(); ++I) if (Cars[I].bOwn && (Cars[I].OffAt >= 0. || Cars[I].OffSince >= 0.) && Cars[I].Car.IsValid() && !Cars[I].Car->IsHidden() && !Cars[I].Car->Driver) Back(I, Now);
        UE_LOG(LogTemp, Display, TEXT("PALM_CHASE begins stars=%d cars=%d lanes=%d t=%.2f"), Level, Cars.Num(), Plan.Streets.Lanes.Num(), Now);
    }

    // He.
    const APalmVehicle* const His = Cast<APalmVehicle>(Pawn);
    if (Pawn && Level >= 2)
    {
        FPalmChase::FHim& Him = Plan.Him;
        const bool bDrove = Him.bDrives, bWasLost = Him.bLost;
        FVector Where;
        bool bKnown = Knows(*Pawn, Where);
        FVector Fwd = Pawn->GetActorForwardVector().GetSafeNormal2D();
        bDrives = His && His->Driver && His->IsRoadVehicle();
        Him.Goes = bDrives && bKnown ? FVector2D(His->Road.Velocity) : FVector2D::ZeroVector;
        Him.Turns = bDrives && bKnown ? His->Road.YawRate : 0.;
        if (FPalmBelief::On())
        {
            // As they saw it last. He drives until somebody has seen him get out, and who does what changes only when all of them look for him, or it would at every corner.
            const FPalmBelief& B = FPalmBelief::Of(World);
            bKnown = !Hero->IsSearching();
            bDrives = B.bDrives;
            Where = B.At;
            Fwd = B.Way;
            Him.Goes = bDrives ? FVector2D(B.Goes) : FVector2D::ZeroVector;
            Him.Turns = bDrives ? B.Turns : 0.;
        }
        Him.Runs = FPalmBelief::On() && !bDrives && FPalmPoliceCrew::CutsOff() ? FVector2D(FPalmBelief::Of(World).Goes) : FVector2D::ZeroVector;
        Him.bSpread = FPalmBelief::On();
        Him.At = FVector2D(Where);
        Him.Way = Fwd.IsNearlyZero() ? FVector2D(1., 0.) : FVector2D(Fwd);
        Him.Half = !bDrives ? FVector2D(45., 45.) : His && His->Hull ? FVector2D(His->Hull->GetUnscaledBoxExtent()) : FVector2D(238., 92.);
        Him.Level = Level;
        Him.bDrives = bDrives;
        Him.bLost = !bKnown;
        if (bDrives && !bDrove) Plan.News.Add(FPalmChase::ENews::Begins);
        if (!bDrives && bDrove && bKnown) Plan.News.Add(FPalmChase::ENews::Foot);
        if (!bKnown && !bWasLost) Plan.News.Add(FPalmChase::ENews::Lost);
    }
    else
    {
        Plan.Him.Goes = FVector2D::ZeroVector;
        Plan.Him.Turns = 0.;
    }

    // The patrol car and the truck that come for him in any case are part of it as long as he drives.
    for (const bool bTruck : { false, true })
        if (APalmVehicle* const V = Unit(bTruck); V && bDrives && V->IsResponding() && !V->IsHidden() && !V->Driver && !V->IsBoarding() && (!bTruck || GPalmChaseTruck != 0) && Find(*V) < 0)
        {
            FPalmPoliceCrew::Go(*V);
            RoundOver(*V);
            const int32 I = Add(*V, false);
            Plan.Units[I].bHere = true;
            Tune(I);
        }
    const FVector Eye = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
    for (int32 I = Cars.Num() - 1; I >= 0; --I)
    {
        FCar& C = Cars[I];
        APalmVehicle* const V = C.Car.Get();
        if (!V || V->Driver || V->IsBoarding()) { Forget(I); continue; }
        if (!C.bOwn && (!bDrives || !V->IsResponding() || V->IsHidden() || (V != Unit(false) && V != Unit(true)) || (Plan.Units[I].bHeavy && GPalmChaseTruck == 0)))
        {
            // On foot it goes about it in its old way.
            V->Steering = 0.f;
            V->RoadWaypoint = FVector::ZeroVector;
            Forget(I);
            continue;
        }
        FPalmChase::FUnit& U = Plan.Units[I];
        if (!Out(I)) continue;
        if (!V->bPatrolUnit) { Forget(I); continue; }
        const FVector At = V->GetActorLocation(), Fwd = V->GetActorForwardVector().GetSafeNormal2D();
        U.At = FVector2D(At);
        U.Way = FVector2D(Fwd);
        U.Goes = FVector2D(V->Road.Velocity);
        U.Turns = V->Road.YawRate;
        C.Away = FVector::Dist(At, Eye);
    }
    // Light on the street and a siren are for the nearest ones; one of them keeps it until another is a good deal nearer.
    for (int32 I = 0; I < Cars.Num(); ++I)
    {
        int32 Nearer = 0;
        for (int32 K = 0; K < Cars.Num(); ++K) Nearer += K != I && Out(K) && Cars[K].Away + (Cars[K].bNear ? 0. : 900.) < Cars[I].Away + (Cars[I].bNear ? 0. : 900.);
        Cars[I].bNear = Nearer < GPalmChaseNear;
    }

    ++Frames;
    See(World, Pawn);
    Plan.See(Now);
    if (Now >= ThinkAt || Now < ThinkAt - 1.) { ThinkAt = Now + .25; Plan.Think(Now); }
    if (PC && Pawn && Level >= 2) Bring(World, *PC, Level, Now);
    Clear(World, PC, Now);
    Tell(Now);
    Say(Hero, Now);
}

void FPalmPoliceNear::FChase::Block(UWorld& World, double Ahead)
{
    const double Now = World.GetTimeSeconds();
    int32 Who[2] = { -1, -1 };
    // Those that wait to be sent for, then new ones, then whoever is farthest away.
    for (int32 K = 0; K < 2 && bRuns; ++K)
    {
        for (int32 I = 0; I < Cars.Num() && Who[K] < 0; ++I) if (Cars[I].bOwn && Cars[I].Car.IsValid() && Cars[I].Car->IsHidden() && I != Who[0]) Who[K] = I;
        if (Who[K] < 0) if (APalmVehicle* const V = Make(World, World.GetFirstPlayerController())) Who[K] = Add(*V, true);
        if (Who[K] < 0) for (int32 I = 0; I < Cars.Num(); ++I) if (Cars[I].bOwn && Cars[I].Car.IsValid() && I != Who[0] && (Who[K] < 0 || Plan.Units[I].Gap > Plan.Units[Who[K]].Gap)) Who[K] = I;
    }
    FVector2D At[2], Way[2];
    if (Who[0] < 0 || Who[1] < 0 || !Plan.Barrier(Ahead, Plan.Units[Who[0]].Half, At, Way))
    {
        UE_LOG(LogTemp, Display, TEXT("PALM_CHASE try block: not now runs=%d lane=%d cars=%d t=%.2f"), bRuns ? 1 : 0, Plan.HisLane, Cars.Num(), Now);
        return;
    }
    for (int32 K = 0; K < 2; ++K)
    {
        APalmVehicle& V = *Cars[Who[K]].Car;
        FVector Place(At[K].X, At[K].Y, PalmMapBeach::RoadSurfaceZCm);
        FHitResult Floor;
        if (V.Surface(Place, Floor)) Place.Z = Floor.ImpactPoint.Z;
        Place.Z += double(V.GroundOffset) + 2.;
        Set(V, Place, FRotator(0., FVector(Way[K].X, Way[K].Y, 0.).Rotation().Yaw, 0.), 0.);
        FPalmChase::FUnit& U = Plan.Units[Who[K]];
        U.At = At[K];
        U.Way = Way[K];
        Plan.Stand(U, Now);
        Cars[Who[K]].OffSince = Cars[Who[K]].OffAt = -1.;
        Tune(Who[K]);
        UE_LOG(LogTemp, Display, TEXT("PALM_CHASE try block id=%d at=(%.0f,%.0f) yaw=%.0f ahead=%.0f t=%.2f"), U.Id, Place.X, Place.Y, V.GetActorRotation().Yaw, Ahead, Now);
    }
}

#if !UE_BUILD_SHIPPING
/** For tests only: what no traffic can be relied on to do in the two seconds that he is at the door. From there on it is a crash like any other. */
void FPalmPoliceNear::FChase::Bump(UWorld& World, double Gap, double Pace)
{
    const APlayerController* const PC = World.GetFirstPlayerController();
    const APawn* const Him = PC ? PC->GetPawn() : nullptr;
    APalmVehicle* His = nullptr;
    APalmVehicle* By = nullptr;
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(&World))
        if (APalmVehicle* const V = Each.Get(); V && Him && V->IsBoarding() && (V == Him || V->Driver == Him)) His = V;
    if (His)
        for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(&World))
        {
            APalmVehicle* const V = Each.Get();
            if (!V || V == His || V->Kind != EPalmVehicleKind::Car || V->Driver || V->IsBoarding() || V->IsHidden() || V->Walker.IsValid() || V->IsInTraffic() || V->bPatrolUnit) continue;
            if (!By || FVector::DistSquared2D(V->GetActorLocation(), His->GetActorLocation()) < FVector::DistSquared2D(By->GetActorLocation(), His->GetActorLocation())) By = V;
        }
    FHitResult Floor;
    FVector At = FVector::ZeroVector;
    if (By)
    {
        At = His->GetActorLocation() - His->GetActorForwardVector().GetSafeNormal2D() * (.5 * (His->Dimensions.X + By->Dimensions.X) + Gap);
        At.Z -= double(His->GroundOffset);
    }
    if (!By || !By->Surface(At, Floor) || FMath::Abs(Floor.ImpactPoint.Z - At.Z) > 60.)
    {
        UE_LOG(LogTemp, Display, TEXT("PALM_CHASE try bump: not now boards=%d by=%s t=%.2f"), His ? 1 : 0, By ? *By->GetName() : TEXT("-"), World.GetTimeSeconds());
        return;
    }
    At.Z = Floor.ImpactPoint.Z + double(By->GroundOffset) + 2.;
    const FRotator Facing(0., His->GetActorRotation().Yaw, 0.);
    By->SetActorLocationAndRotation(At, Facing, false, nullptr, ETeleportType::TeleportPhysics);
    By->Road.ResetMotion();
    By->Road.Velocity = Facing.Vector() * Pace;
    By->Speed = float(Pace);
    By->VerticalSpeed = By->Throttle = By->Steering = 0.f;
    By->bBrake = false;
    By->SetActorTickInterval(0.f);
    By->SetActorTickEnabled(true);
    UE_LOG(LogTemp, Display, TEXT("PALM_CHASE try bump car=%s by=%s out=%d into=%.2f gap=%.0f pace=%.0f t=%.2f"), *His->GetName(), *By->GetName(), His->BoardingPhase == APalmVehicle::EBoardingPhase::Exit ? 1 : 0, His->GetBoardingProgress(), Gap, Pace, World.GetTimeSeconds());
}
#endif

void FPalmPoliceNear::FChase::Tail(UWorld& World, double Behind)
{
    const double Now = World.GetTimeSeconds(), Pace = Plan.Him.Goes.Size();
    // One that waits to be sent for, then a new one, then whoever is farthest away.
    int32 Who = -1;
    for (int32 I = 0; I < Cars.Num() && Who < 0; ++I) if (Cars[I].bOwn && Cars[I].Car.IsValid() && Cars[I].Car->IsHidden()) Who = I;
    if (Who < 0 && bRuns) if (APalmVehicle* const V = Make(World, World.GetFirstPlayerController())) Who = Add(*V, true);
    if (Who < 0) for (int32 I = 0; I < Cars.Num(); ++I) if (Cars[I].bOwn && Cars[I].Car.IsValid() && (Who < 0 || Plan.Units[I].Gap > Plan.Units[Who].Gap)) Who = I;
    if (!bRuns || Who < 0 || !Plan.Streets.Lanes.IsValidIndex(Plan.HisLane) || Pace < 300.)
    {
        UE_LOG(LogTemp, Display, TEXT("PALM_CHASE try tail: not now runs=%d lane=%d cars=%d pace=%.0f t=%.2f"), bRuns ? 1 : 0, Plan.HisLane, Cars.Num(), Pace, Now);
        return;
    }
    APalmVehicle& V = *Cars[Who].Car;
    const FPalmChase::FLane& L = Plan.Streets.Lanes[Plan.HisLane];
    const double His = (Plan.Him.At - L.A) | L.Way;
    FPalmChase::FPlace Place;
    Place.Way = L.Way;
    Place.Part = FPalmChase::EPart::Tail;
    Place.Lane = Plan.HisLane;
    Place.Pace = Pace;
    // A little farther back while something else is there.
    bool bFree = false;
    for (int32 K = 0; K < 7 && !bFree; ++K)
    {
        Place.Along = His - Behind - K * 250.;
        Place.At = L.A + L.Way * Place.Along;
        bFree = true;
        for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(&World))
        {
            const APalmVehicle* const W = Each.Get();
            if (!W || W == &V || W->IsHidden()) continue;
            const FVector2D To = FVector2D(W->GetActorLocation()) - Place.At;
            bFree &= FMath::Abs(To.X * L.Way.Y - To.Y * L.Way.X) > 230. || FMath::Abs(To | L.Way) > 560.;
        }
    }
    FVector At(Place.At.X, Place.At.Y, PalmMapBeach::RoadSurfaceZCm);
    FHitResult Floor;
    if (!bFree || !V.Surface(At, Floor) || FMath::Abs(Floor.ImpactPoint.Z - At.Z) > 60.)
    {
        UE_LOG(LogTemp, Display, TEXT("PALM_CHASE try tail: no room free=%d at=(%.0f,%.0f) t=%.2f"), bFree ? 1 : 0, At.X, At.Y, Now);
        return;
    }
    At.Z = Floor.ImpactPoint.Z + double(V.GroundOffset) + 2.;
    Mend(V);
    Set(V, At, FRotator(0., FVector(L.Way.X, L.Way.Y, 0.).Rotation().Yaw, 0.), Pace);
    FPalmChase::FUnit& U = Plan.Units[Who];
    Plan.Put(U, Place, Now);
    U.ReadyAt = Now + 4.;
    Cars[Who].OffSince = Cars[Who].OffAt = -1.;
    Cars[Who].Said = FPalmChase::EPart::None;
    Tune(Who);
    UE_LOG(LogTemp, Display, TEXT("PALM_CHASE try tail id=%d at=(%.0f,%.0f) behind=%.0f pace=%.0f t=%.2f"), U.Id, At.X, At.Y, His - Place.Along, Pace, Now);
}

// ---------------------------------------------------------------- what the rest of the police asks

void FPalmPoliceNear::ChaseStep(UWorld& World)
{
    const uint64 Began = FPlatformTime::Cycles64();
    GPalmPoliceChase.Step(World);
    GPalmPoliceChase.Cycles += FPlatformTime::Cycles64() - Began;
}

void FPalmPoliceNear::ChaseFleet(UWorld& World)
{
    // While the screen is still black: as many as five stars ask for before the patrol car is there. More are made only for those he takes.
    FChase& C = GPalmPoliceChase;
    if (C.Of.Get() != &World) { C = FChase(); C.Of = &World; }
    for (int32 I = 0; I < 5 && GPalmChase != 0; ++I) if (APalmVehicle* const V = C.Make(World, nullptr)) C.Add(*V, true);
}

bool FPalmPoliceNear::ChaseHas(const APalmVehicle& V)
{
    const FChase& C = GPalmPoliceChase;
    const int32 I = C.bRuns ? C.Find(V) : -1;
    return I >= 0 && C.Out(I) && V.bResponding && !V.Driver;
}

bool FPalmPoliceNear::ChaseSpare(const APalmVehicle& V)
{
    const int32 I = GPalmPoliceChase.Find(V);
    return I >= 0 && GPalmPoliceChase.Cars[I].bOwn;
}

float FPalmPoliceNear::ChaseDrive(APalmVehicle& V)
{
    FChase& C = GPalmPoliceChase;
    const int32 I = C.Find(V);
    if (I < 0) return 0.f;
    V.Steering = 0.f;
    V.bBrake = false;
    if (V.Walker.IsValid()) return 0.f;         // he is on his way to its door
    if (FPalmPoliceCrew::Waits(V)) return 0.f;  // its officers are out, or run back to it
    const uint64 Began = FPlatformTime::Cycles64();
    FPalmChase::FUnit& U = C.Plan.Units[I];
    const FVector Fwd = V.GetActorForwardVector().GetSafeNormal2D();
    U.At = FVector2D(V.GetActorLocation());
    U.Way = FVector2D(Fwd);
    U.Goes = FVector2D(V.Road.Velocity);
    U.Turns = V.Road.YawRate;
    C.Tune(I);
    C.Plan.Drive(U, V.GetWorld()->GetTimeSeconds());
    V.Steering = float(U.Wheel);
    V.bBrake = U.bHand;
    const float Pace = U.Pace > 0. ? ClipPathClear(V, float(U.Pace), false, float(U.Bend)) : float(U.Pace);
    C.Cycles += FPlatformTime::Cycles64() - Began;
    return Pace;
}

bool FPalmPoliceNear::ChaseBrings(const APawn& Pawn)
{
    if (GPalmChase == 0 || !LawOn()) return false;
    if (const APalmVehicle* const His = Cast<APalmVehicle>(&Pawn); His && His->Driver && His->IsRoadVehicle()) return true;
    // He has got out, and two of those who were after him are here.
    const FChase& C = GPalmPoliceChase;
    int32 Here = 0;
    for (int32 I = 0; I < C.Cars.Num() && C.bRuns; ++I) Here += C.Cars[I].bOwn && C.Out(I) && FVector2D::DistSquared(C.Plan.Units[I].At, FVector2D(Pawn.GetActorLocation())) < FMath::Square(10000.);
    return Here >= 2;
}

bool FPalmPoliceNear::ChaseHoldsTruck(const APawn& Pawn, int32 Level) { return GPalmChaseTruck != 0 && Level < 4 && ChaseBrings(Pawn); }

bool FPalmPoliceNear::ChaseShows(const APalmVehicle& V, bool bSiren)
{
    const FChase& C = GPalmPoliceChase;
    const int32 I = C.bRuns ? C.Find(V) : -1;
    if (I < 0 || !C.Out(I)) return true;
    return C.Cars[I].bNear && !(bSiren && C.Plan.Units[I].Part == FPalmChase::EPart::Seek && C.Plan.Units[I].bLets);        // round the blocks they go without it
}

void FPalmPoliceNear::ChaseOut(TArray<APalmVehicle*>& Out)
{
    Out.Reset();
    const FChase& C = GPalmPoliceChase;
    for (int32 I = 0; I < C.Cars.Num() && C.bRuns; ++I) if (C.Cars[I].bOwn && C.Out(I)) if (APalmVehicle* const V = C.Cars[I].Car.Get()) Out.Add(V);
}
