#include "PalmGait.h"
#include "Components/CapsuleComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GulfCharacter.h"
#include "HAL/IConsoleManager.h"
#include "PalmCarSignals.h"
#include "PalmCityState.h"
#include "PalmMotion.h"
#include "PalmPuffs.h"
#include "PalmStagger.h"
#include "PalmVehicle.h"
#include <atomic>

DEFINE_LOG_CATEGORY_STATIC(LogPalmGait, Log, All);

namespace
{
TAutoConsoleVariable<int32> CVarGait(TEXT("palm.Gait"), 1,
    TEXT("1 = the player's weight goes into the ground: his feet stop at what is in his way, he leans into a start and back out of a stop, and a shoe that bears weight stays where it is. 0 = none of it, as before."));
TAutoConsoleVariable<int32> CVarBlocked(TEXT("palm.Gait.Blocked"), 1,
    TEXT("1 = who walks, runs or pushes against a wall, a car or a person stops his feet at once and puts a hand to it. 0 = only who sprints into it, everybody else runs on the spot, as before."));
TAutoConsoleVariable<int32> CVarStop(TEXT("palm.Gait.Stop"), 1,
    TEXT("1 = he comes to a halt within two or three steps after a jog or a sprint. 0 = he runs out over four or five metres, as before."));
TAutoConsoleVariable<int32> CVarWeight(TEXT("palm.Gait.Weight"), 1,
    TEXT("1 = his body leans the way his pace changes: back with the knees giving way when he brakes, forward when he sets off, into a bend. 0 = only what the clips have."));
TAutoConsoleVariable<int32> CVarPlant(TEXT("palm.Gait.Plant"), 1,
    TEXT("1 = a shoe that has come down stays where it is, ball and heading, until it lifts, and the hip goes down for the leg that cannot reach. 0 = as the clips and the older layers have it."));
TAutoConsoleVariable<int32> CVarLock(TEXT("palm.Gait.Lock"), 1,
    TEXT("1 = a shoe on the ground is never dragged along: what the hip cannot give the heel gives, round the ball, and then the other shoe takes him and this one goes after it with a step. 0 = more than 22 cm off its clip it is dragged, as before."));

constexpr float StopJogFrom = .56f, StopJogTo = 1.02f, StopJogPace = 1.10f;              // seconds of the clip: from just before the shoe that brakes comes down
constexpr float StopSprintFrom = .92f, StopSprintTo = 1.36f, StopSprintPace = 1.14f;

std::atomic<float> GToldBack{0.f}, GToldFore{0.f}, GToldKept{0.f}, GToldGave{0.f};
void More(std::atomic<float>& Most, float Value) { if (Value > Most.load(std::memory_order_relaxed)) Most.store(Value, std::memory_order_relaxed); }

TAutoConsoleVariable<int32> CVarDust(TEXT("palm.Gait.Dust"), 1,
    TEXT("A shoe that stops him out of a run or turns him round raises a little dust, where the ground is dry. 0: none."));
TAutoConsoleVariable<int32> CVarGaitLog(TEXT("palm.Gait.Log"), 0,
    TEXT("1: a line PALM_GAIT step for every shoe that moves more than four centimetres while it bears weight, with when it began to, in how many pictures the grip had it and what it did with it then. 2: more than two."));
struct { std::atomic<int32> State{0}; std::atomic<float> Kept{0.f}, Low{0.f}; } GHeldShoes[2];
std::atomic<float> GSetsOff{0.f};
constexpr float DustSlows = 520.f, DustRate = 170.f, DustPace = 330.f, DustWet = .25f, DustLate = .8f;       // cm/s2, deg/s, cm/s he came with, how wet the ground may be, and how many of the pictures may come late
constexpr double DustRoofFrom = 210., DustRoofTo = 1500.;        // cm over the ground: from over his head to where a ceiling may be

/** A few pale flakes, low over the ground, the way he was going. */
bool Raise(const AGulfCharacter& Hero, const FVector& At, const FVector& Way, float Power)
{
    const auto& City = PalmCity::Now(Hero.GetWorld());
    UPalmPuffs* const Puffs = City.Wet > DustWet || City.Late > DustLate ? nullptr : UPalmPuffs::In(&Hero);
    if (!Puffs) return false;
    // The floors inside are clean.
    if (Hero.GetWorld()->LineTraceTestByChannel(At + FVector(0., 0., DustRoofFrom), At + FVector(0., 0., DustRoofTo), ECC_Visibility, FCollisionQueryParams(SCENE_QUERY_STAT(PalmGaitDust), false, &Hero))) return false;
    const FVector Side(-Way.Y, Way.X, 0.);
    const int32 Cloud = Puffs->NewCloud();
    for (int32 I = 0; I < 5; ++I)
    {
        FPalmPuff P;
        P.At = At + Way * (3. + 5. * I) + Side * (I % 2 ? 4. : -4.) + FVector(0., 0., 3.);
        P.V = (Way * (50. + 38. * I) + Side * (I % 2 ? 26. : -26.)) * double(Power) + FVector(0., 0., 16.);
        P.Width = 9.f + 2.5f * I;
        P.Grow = 52.f;
        P.Life = .5f + .09f * I;
        P.Opacity = .17f * Power;
        P.Dark = P.DarkTo = .06f;
        P.Rise = 10.f;
        P.Drag = 4.5f;
        P.Floor = float(At.Z);
        P.Cloud = Cloud;
        Puffs->Add(P);
    }
    return true;
}

constexpr float MeasureDown = .8f;             // cm over its lowest: so far a ball still bears weight
constexpr float MeasureFalls = 40.f;            // cm/s up or down: faster, and it does not yet, or no more
constexpr float MeasureLands = 130.f, MeasureSkims = 220.f;       // cm/s over the ground
constexpr float MeasureLeast = .07f;            // seconds: shorter is no step
constexpr float MeasureCreeps = 2.f, MeasureCrept = 6.f;          // cm/s its lowest comes up by itself, for the next kerb. Faster, as it was, and a shoe that swings slowly through the air counts as one on the ground
constexpr float MeasureMarch = 45.f;            // cm/s: a shoe that goes faster than this under a man who does not move walks on the spot

enum EMeasured { Walks, Jogs, Sprints, Stops, Turns, Reels, MeasuredNum };        // the last: a blow had his feet, PalmStagger
const TCHAR* const MeasuredNames[MeasuredNum] = {TEXT("walk"), TEXT("jog"), TEXT("sprint"), TEXT("stop"), TEXT("turn"), TEXT("reel")};

struct FMeasuredShoe
{
    FVector Last = FVector::ZeroVector, At = FVector::ZeroVector;
    float Floor = 0.f, Seconds = 0.f, Far = 0.f, Fastest = 0.f, Turned = 0.f, Speed = 0.f;
    bool bSeen = false, bDown = false, bKeys = true, bReels = false;
    float Went = -1.f, WentKept = 0.f, WentLow = 0.f;      // seconds after it came down, and what the grip had of it then
    int32 Seen = 0, Held = 0, WentState = 0;
    double Came = -1., Stood = -1.;                         // of palm.Gait.Shown alone: the first and the last picture of this step, in seconds of the world
};
struct FMeasuredSums { int32 Steps = 0; float Sum = 0.f, Most = 0.f; };
struct FMeasured
{
    TWeakObjectPtr<const AGulfCharacter> Hero;
    FMeasuredShoe Shoes[2], Crude[2];                               // the latter as it was measured before: see Measure
    FMeasuredSums Sums[MeasuredNum], CrudeSums[MeasuredNum];
    FTransform World = FTransform::Identity;
    double Shown = -1.;                             // the pose he showed last
    float Turning = 0.f;                            // degrees since then
    FVector Place = FVector::ZeroVector;
    float Yaw = 0.f, Held = 0.f, March = 0.f, Quiet = 0.f, Since = 0.f;
    float HeldAll = 0.f, MarchAll = 0.f, StoppedAfter = 0.f, StoppedMost = 0.f;
    float Speed = 0.f, Slows = 0.f, Fast = 0.f;     // cm/s, cm/s2, and the pace he had a moment ago
    int32 Blocks = 0, Dusts = 0;
    double Time = 0.;                               // of the last picture, in seconds of the world
    bool bHas = false, bThis = false;               // the latter: what was measured last was the pose of that picture, and not of the one before
};
FMeasured GMeasured;

// The pose that was asked for last and the one before: where he stood, and when, in seconds of his mesh.
struct FAsked { FTransform World = FTransform::Identity; double At = 0.; };
struct { TWeakObjectPtr<const USkeletalMeshComponent> Mesh; FAsked Now, Last; uint32 Before = 0; } GAsked;

/** One picture of one shoe. 1: it has just come down. 2: a step with it is over. */
int32 Follow(FMeasuredShoe& S, int32 I, const FVector& At, double Ground, float Dt, float Creeps, float Speed, float Turned, bool bKeys, bool bReels)
{
    const float High = float(At.Z - Ground);
    const FVector Went = S.bSeen ? (At - S.Last) / Dt : FVector::ZeroVector;
    S.Floor = S.bSeen ? FMath::Min(S.Floor + Creeps * Dt, High) : High;
    S.Last = At;
    S.Speed = float(Went.Size2D());
    // One that skims over the ground on its way forward does not bear anything.
    const bool bDown = S.bSeen && High < S.Floor + MeasureDown && FMath::Abs(Went.Z) < MeasureFalls && S.Speed < (S.bDown ? MeasureSkims : MeasureLands), bWas = S.bDown;
    S.bSeen = true;
    S.bDown = bDown;
    if (!bDown) return bWas && S.Seconds >= MeasureLeast && S.Fastest > 40.f ? 2 : 0;
    if (!bWas)
    {
        S.At = At;
        S.Seconds = S.Far = S.Fastest = S.Turned = 0.f;
        S.Went = -1.f;
        S.Seen = S.Held = 0;
        S.bKeys = true;
        S.bReels = false;
    }
    S.Seconds += Dt;
    S.Far = FMath::Max(S.Far, float(FVector::Dist2D(At, S.At)));
    S.Fastest = FMath::Max(S.Fastest, Speed);
    S.Turned += Turned;
    S.bKeys &= bKeys;
    S.bReels |= bReels;
    ++S.Seen;
    S.Held += GHeldShoes[I].State == 1 ? 1 : 0;
    if (S.Went < 0.f && S.Far > 1.f)
    {
        S.Went = S.Seconds;
        S.WentState = GHeldShoes[I].State;
        S.WentKept = GHeldShoes[I].Kept;
        S.WentLow = GHeldShoes[I].Low;
    }
    return bWas ? 0 : 1;
}

EMeasured Kind(const FMeasuredShoe& S) { return S.bReels ? Reels : S.Turned > 40.f ? Turns : !S.bKeys ? Stops : S.Fastest > 430.f ? Sprints : S.Fastest > 165.f ? Jogs : Walks; }

void Count(FMeasuredSums& Of, float Far)
{
    ++Of.Steps;
    Of.Sum += Far;
    Of.Most = FMath::Max(Of.Most, Far);
}

void Say(FMeasured& M)
{
    FString Text, Crude;
    int32 Steps = 0;
    for (int32 I = 0; I < MeasuredNum; ++I)
    {
        const FMeasuredSums& S = M.Sums[I];
        const FMeasuredSums& C = M.CrudeSums[I];
        Steps += S.Steps;
        if (S.Steps > 0) Text += FString::Printf(TEXT(" %s %d steps slide %.1f most %.1f |"), MeasuredNames[I], S.Steps, S.Sum / S.Steps, S.Most);
        if (C.Steps > 0) Crude += FString::Printf(TEXT(" %s=%d/%.1f/%.1f"), MeasuredNames[I], C.Steps, C.Sum / C.Steps, C.Most);
    }
    // crude: the same steps as this line counted them up to now, steps/mean/most.
    if (Steps > 0 || M.Blocks > 0)
        UE_LOG(LogPalmGait, Display, TEXT("PALM_GAIT%s blocked %d times %.1f s, feet went on for %.2f s in all, %.2f s at most (cm a shoe moves over the ground while it bears weight) lean back %.0f fore %.0f deg, kept %.0f gave %.0f cm, dust %d times, on=%d blocked=%d stop=%d weight=%d plant=%d lock=%d crude%s"),
            *Text, M.Blocks, M.HeldAll, M.MarchAll, M.StoppedMost, GToldBack.exchange(0.f), GToldFore.exchange(0.f), GToldKept.exchange(0.f), GToldGave.exchange(0.f), M.Dusts,
            CVarGait.GetValueOnGameThread(), CVarBlocked.GetValueOnGameThread(), CVarStop.GetValueOnGameThread(), CVarWeight.GetValueOnGameThread(), CVarPlant.GetValueOnGameThread(), CVarLock.GetValueOnGameThread(), *Crude);
    for (int32 I = 0; I < MeasuredNum; ++I) M.Sums[I] = M.CrudeSums[I] = FMeasuredSums();
    M.HeldAll = M.MarchAll = M.StoppedMost = M.Since = 0.f;
    M.Blocks = M.Dusts = 0;
}

// ---- palm.Gait.Shown: what is drawn, a line a picture, for whoever measures it from outside. While it is 0 nothing listens.
void ShownTurned(IConsoleVariable* Variable);
TAutoConsoleVariable<int32> CVarShown(TEXT("palm.Gait.Shown"), 0,
    TEXT("1: a line PALM_SHOWN for every picture, with his bones as they are drawn in it, the ground under his shoes and what the grip and the measure say of them, and a line PALM_GAIT count for every step. 0: none, and nothing listens."),
    FConsoleVariableDelegate::CreateStatic(&ShownTurned));
constexpr double ShownHeel = 5.5, ShownUp = 45., ShownDown = 120.;       // cm: the heel behind the ankle, and from where to where the ground is looked for
bool GShows = false;
FDelegateHandle GShownTick;
TWeakObjectPtr<const APalmVehicle> GShownCar;

/** All of a picture is done, the pose, the capsule and the car: this is what gets drawn. */
void Shown(UWorld* World, ELevelTick, float Dt)
{
    const FMeasured& M = GMeasured;
    const AGulfCharacter* const Hero = M.Hero.Get();
    if (!World || !Hero || Hero->GetWorld() != World || Dt <= 0.f) return;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmGaitShown), false, Hero);
    const USkinnedMeshComponent* Mesh = nullptr;
    float Speed = float(Hero->GetVelocity().Size2D());
    const bool bRides = Hero->IsHidden();
    if (!bRides)
    {
        static const FName Outfit(TEXT("Outfit"));
        Mesh = Hero->GetMesh();
        for (const USceneComponent* const Part : Hero->GetMesh()->GetAttachChildren())
            if (const USkinnedMeshComponent* const Clothes = Cast<USkinnedMeshComponent>(Part); Clothes && Clothes->GetFName() == Outfit && Clothes->GetSkinnedAsset()) Mesh = Clothes;
    }
    else
    {
        if (!GShownCar.IsValid() || GShownCar->GetDriverCharacter() != Hero)
        {
            GShownCar = nullptr;
            for (TActorIterator<APalmVehicle> It(World); It && !GShownCar.IsValid(); ++It)
                if (It->GetDriverCharacter() == Hero) GShownCar = *It;
        }
        if (const APalmVehicle* const Car = GShownCar.Get())
        {
            const FPalmCarLook Look = UPalmCarSignals::LookOf(*Car);
            Mesh = Look.Rider;
            Speed = FMath::Abs(Look.Speed);
            Query.AddIgnoredActor(Car);
        }
    }
    if (!Mesh) return;

    static const TCHAR* const Wholes[6] = {TEXT("foot_l"), TEXT("ball_l"), TEXT("foot_r"), TEXT("ball_r"), TEXT("pelvis"), TEXT("head")};
    static const TCHAR* const Places[6] = {TEXT("calf_l"), TEXT("calf_r"), TEXT("lowerarm_l"), TEXT("lowerarm_r"), TEXT("hand_l"), TEXT("hand_r")};
    FString Text;
    FVector Shoes[4];
    for (int32 I = 0; I < 6; ++I)
    {
        const FTransform Bone = Mesh->GetSocketTransform(Wholes[I], RTS_World);
        const FVector At = Bone.GetLocation();
        const FQuat Q = Bone.GetRotation();
        Text += FString::Printf(TEXT(" %s=%.3f,%.3f,%.3f,%.5f,%.5f,%.5f,%.5f"), Wholes[I], At.X, At.Y, At.Z, Q.X, Q.Y, Q.Z, Q.W);
        if (I < 4) Shoes[I] = At;
    }
    for (const TCHAR* const Name : Places)
    {
        const FVector At = Mesh->GetSocketTransform(Name, RTS_World).GetLocation();
        Text += FString::Printf(TEXT(" %s=%.3f,%.3f,%.3f"), Name, At.X, At.Y, At.Z);
    }
    for (int32 I = 0; I < 4; ++I)
    {
        const FVector At = Shoes[I] + (I % 2 == 0 ? (Shoes[I] - Shoes[I + 1]).GetSafeNormal2D() * ShownHeel : FVector::ZeroVector);
        FHitResult Hit;
        const bool bHit = World->LineTraceSingleByChannel(Hit, At + FVector(0., 0., ShownUp), At - FVector(0., 0., ShownDown), ECC_Pawn, Query) && !Hit.bStartPenetrating;
        Text += I == 0 ? TEXT(" floor=") : TEXT(",");
        Text += bHit ? FString::Printf(TEXT("%.3f"), Hit.ImpactPoint.Z) : FString(TEXT("nan"));
    }
    const UCharacterMovementComponent* const Move = Hero->GetCharacterMovement();
    UE_LOG(LogPalmGait, Display, TEXT("PALM_SHOWN f=%llu t=%.4f dt=%.4f who=%s%s speed=%.1f keys=%d lock=%d/%d new=%d/%d crude=%d/%d of=%d kept=%.1f/%.1f"), uint64(GFrameCounter), World->GetTimeSeconds(), Dt,
        bRides ? TEXT("rider") : TEXT("hero"), *Text, Speed, Move && !Move->GetCurrentAcceleration().IsNearlyZero() ? 1 : 0, GHeldShoes[0].State.load(), GHeldShoes[1].State.load(), M.Shoes[0].bDown ? 1 : 0, M.Shoes[1].bDown ? 1 : 0,
        M.Crude[0].bDown ? 1 : 0, M.Crude[1].bDown ? 1 : 0, M.bThis ? 0 : 1, GHeldShoes[0].Kept.load(), GHeldShoes[1].Kept.load());
}

void ShownTurned(IConsoleVariable* Variable)
{
    const bool bShows = Variable && Variable->GetInt() != 0;
    if (bShows == GShows) return;
    GShows = bShows;
    if (GShows) GShownTick = FWorldDelegates::OnWorldPostActorTick.AddStatic(&Shown);
    else FWorldDelegates::OnWorldPostActorTick.Remove(GShownTick);
    GShownTick = GShows ? GShownTick : FDelegateHandle();
}

/** Of palm.Gait.Shown: when a step began and ended, and a line for it, however little it slid. Of: the picture this pose belongs to. */
void Note(const TCHAR* Which, int32 I, FMeasuredShoe& S, int32 Did, double Of)
{
    if (Did == 1) S.Came = Of;
    if (S.bDown) S.Stood = Of;
    else if (Did == 2)
        UE_LOG(LogPalmGait, Display, TEXT("PALM_GAIT count %s %s %s from=%.4f to=%.4f far=%.2f"), Which, I == 0 ? TEXT("left") : TEXT("right"), MeasuredNames[Kind(S)], S.Came, S.Stood, S.Far);
}
}

bool PalmGait::On() { return CVarGait.GetValueOnGameThread() != 0; }
bool PalmGait::Blocked() { return CVarGait.GetValueOnGameThread() != 0 && CVarBlocked.GetValueOnGameThread() != 0; }
bool PalmGait::Stop() { return CVarGait.GetValueOnGameThread() != 0 && CVarStop.GetValueOnGameThread() != 0; }
bool PalmGait::Weight() { return CVarGait.GetValueOnGameThread() != 0 && CVarWeight.GetValueOnGameThread() != 0; }
bool PalmGait::Plant() { return CVarGait.GetValueOnGameThread() != 0 && CVarPlant.GetValueOnGameThread() != 0; }
bool PalmGait::Lock() { return Plant() && CVarLock.GetValueOnGameThread() != 0; }

void PalmGait::Window(const FPalmLead& Clip, float& From, float& To)
{
    From = Clip.From;
    To = Clip.To;
    static const FName Jog(TEXT("JogStop")), Sprint(TEXT("SprintStop"));
    const bool bJog = Clip.Slot == Jog;
    if ((!bJog && Clip.Slot != Sprint) || !Stop()) return;
    const float Least = bJog ? StopJogFrom : StopSprintFrom, Most = bJog ? StopJogTo : StopSprintTo;
    if (From >= Least || Clip.End <= Most) return;        // another table, with later entries of its own
    From = Least;
    To = Most;
}

float PalmGait::Pace(const FPalmLead& Clip)
{
    static const FName Jog(TEXT("JogStop")), Sprint(TEXT("SprintStop"));
    if ((Clip.Slot != Jog && Clip.Slot != Sprint) || !Stop()) return 1.f;
    return Clip.Slot == Jog ? StopJogPace : StopSprintPace;
}

void PalmGait::Told(float Back, float Fore, float Kept, float Gave)
{
    More(GToldBack, Back);
    More(GToldFore, Fore);
    More(GToldKept, Kept);
    More(GToldGave, Gave);
}

void PalmGait::Held(int32 Shoe, int32 State, float Kept, float Low)
{
    GHeldShoes[Shoe].State = State;
    GHeldShoes[Shoe].Kept = Kept;
    GHeldShoes[Shoe].Low = Low;
}

void PalmGait::Asked(const USkeletalMeshComponent& Mesh, float Dt)
{
    if (GAsked.Mesh.Get() != &Mesh) GAsked.Now = {Mesh.GetComponentTransform(), 0.};
    GAsked.Mesh = &Mesh;
    GAsked.Last = GAsked.Now;
    GAsked.Now = {Mesh.GetComponentTransform(), GAsked.Last.At + Dt};
    GAsked.Before = Mesh.GetBoneTransformRevisionNumber();
}

void PalmGait::SetsOff(float Share) { GSetsOff = Share; }
float PalmGait::SetsOff() { return GSetsOff; }

void PalmGait::Measure(const AGulfCharacter& Hero, float Dt)
{
    static const FName Balls[2] = {TEXT("ball_l"), TEXT("ball_r")};
    FMeasured& M = GMeasured;
    const USkeletalMeshComponent* const Mesh = Hero.GetMesh();
    const UCharacterMovementComponent* const Move = Hero.GetCharacterMovement();
    if (!Mesh || !Move || Dt < .002f) return;
    if (M.Hero.Get() != &Hero) { M = FMeasured(); M.Hero = &Hero; }

    // The workers may have his new pose ready before this is asked, or not: the bones are those of this picture or still of the last one. Each goes with the place he had when it was asked for.
    // It used to be the last one's in any case, and then a shoe seemed to slide by as much as he goes in a picture, now and then: 6 cm of a sprint, 11 when they come late. Crude counts like that still.
    const FTransform Then = M.World;
    M.World = Mesh->GetComponentTransform();
    M.bThis = Mesh->GetBoneTransformRevisionNumber() != GAsked.Before;
    const FAsked& Pose = M.bThis ? GAsked.Now : GAsked.Last;
    const double Time = Hero.GetWorld()->GetTimeSeconds(), Of = M.bThis ? Time : M.Time;
    M.Time = Time;
    const float Between = float(Pose.At - M.Shown);
    M.Shown = Pose.At;
    const FVector Here = Hero.GetActorLocation(), Step = Here - M.Place;
    const float Yaw = float(Hero.GetActorRotation().Yaw), Turned = FMath::FindDeltaAngleDegrees(M.Yaw, Yaw);
    const bool bHad = M.bHas && Dt < .1f && Step.SizeSquared() < FMath::Square(150.);
    M.Place = Here; M.Yaw = Yaw; M.bHas = true;
    if (!bHad || !Move->IsMovingOnGround() || Hero.IsDead() || Hero.bIsCrouched || Hero.IsBoardWalking())
    {
        for (int32 I = 0; I < 2; ++I) M.Shoes[I] = M.Crude[I] = FMeasuredShoe();
        M.Held = M.March = M.Slows = M.Speed = M.Fast = M.Turning = 0.f;
        return;
    }
    const float Speed = float(Step.Size2D()) / Dt;
    const bool bKeys = !Move->GetCurrentAcceleration().IsNearlyZero();
    M.Slows += ((M.Speed - Speed) / Dt - M.Slows) * (1.f - FMath::Exp(-Dt / .07f));
    M.Speed = Speed;
    M.Fast = FMath::Max(Speed, M.Fast - 500.f * Dt);
    M.Turning += FMath::Abs(Turned);
    const bool bReels = PalmStagger::Holds(Hero), bShows = GAsked.Mesh.Get() == Mesh && Between > .002f;
    float Fastest = 0.f;
    for (int32 I = 0; I < 2; ++I)
    {
        FMeasuredShoe& S = M.Shoes[I];
        const FVector Bone = Mesh->GetSocketTransform(Balls[I], RTS_Component).GetLocation();
        FMeasuredShoe& C = M.Crude[I];
        const int32 DidC = Follow(C, I, Then.TransformPosition(Bone), Then.GetLocation().Z, Dt, MeasureCrept, Speed, FMath::Abs(Turned), bKeys, false);
        if (DidC == 2) Count(M.CrudeSums[Kind(C)], C.Far);
        if (GShows) Note(TEXT("crude"), I, C, DidC, Of);
        if (bShows)
        {
            const FVector At = Pose.World.TransformPosition(Bone);
            const double Ground = Pose.World.GetLocation().Z;
            if (Between > .15f) S = FMeasuredShoe();
            const int32 Did = Follow(S, I, At, Ground, Between, MeasureCreeps, Speed, M.Turning, bKeys, bReels);
            if (GShows) Note(TEXT("new"), I, S, Did, Of);
            if (Did == 1 && M.Fast > DustPace && (M.Slows > DustSlows || FMath::Abs(Turned) / Dt > DustRate) && PalmGait::Weight() && CVarDust.GetValueOnGameThread() != 0
                && Raise(Hero, FVector(At.X, At.Y, Ground), Step.SizeSquared2D() > 1. ? Step.GetSafeNormal2D() : Hero.GetActorForwardVector(), FMath::Clamp(M.Fast / 690.f, .5f, 1.f))) ++M.Dusts;
            if (Did == 2)
            {
                const EMeasured Went = Kind(S);
                Count(M.Sums[Went], S.Far);
                const int32 Log = CVarGaitLog.GetValueOnGameThread();
                if (Log != 0 && S.Far > (Log > 1 ? 2.f : 4.f))
                {
                    static const TCHAR* const States[3] = {TEXT("let it go"), TEXT("held it"), TEXT("took it along")};
                    const UPalmMotionAnimInstance* const Anim = Cast<UPalmMotionAnimInstance>(Mesh->GetAnimInstance());
                    UE_LOG(LogPalmGait, Display, TEXT("PALM_GAIT step %s of a %s: %.2f s on the ground, moved %.1f cm from %.2f s on, the grip had it in %d of %d pictures (%s, %.0f cm/s), then it %s %.1f cm off the clip, %.1f cm high, at t=%.2f"), I == 0 ? TEXT("left") : TEXT("right"),
                        MeasuredNames[Went], S.Seconds, S.Far, S.Went, S.Held, S.Seen, Anim ? *Anim->LeadRole.ToString() : TEXT("-"), Speed, States[FMath::Clamp(S.WentState, 0, 2)], S.WentKept, S.WentLow, Hero.GetWorld()->GetTimeSeconds());
                }
            }
        }
        Fastest = FMath::Max(Fastest, S.Speed);
    }
    if (bShows) M.Turning = 0.f;

    // He asks to go and does not get anywhere: how long do the legs go on?
    if (bKeys && Speed < 25.f)
    {
        const float Before = M.Held;
        M.Held += Dt;
        if (Before < .25f && M.Held >= .25f) { ++M.Blocks; M.HeldAll += Before; M.StoppedAfter = 0.f; }
        if (Fastest > MeasureMarch) { M.March += Dt; M.StoppedAfter = M.Held; }
        if (M.Held >= .25f) { M.HeldAll += Dt; M.StoppedMost = FMath::Max(M.StoppedMost, M.StoppedAfter); }
    }
    else
    {
        if (M.Held >= .25f) M.MarchAll += M.March;
        M.Held = M.March = M.StoppedAfter = 0.f;
    }
    M.Quiet = Speed < 8.f && !bKeys ? M.Quiet + Dt : 0.f;
    M.Since += Dt;
    if ((M.Quiet > .7f && M.Quiet - Dt <= .7f) || M.Since > 15.f) Say(M);
}
