#include "PalmGait.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GulfCharacter.h"
#include "HAL/IConsoleManager.h"
#include "PalmCityState.h"
#include "PalmMotion.h"
#include "PalmPuffs.h"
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

constexpr float StopJogFrom = .56f, StopJogTo = 1.02f, StopJogPace = 1.10f;              // seconds of the clip: from just before the shoe that brakes comes down
constexpr float StopSprintFrom = .92f, StopSprintTo = 1.36f, StopSprintPace = 1.14f;

std::atomic<float> GToldBack{0.f}, GToldFore{0.f}, GToldKept{0.f}, GToldGave{0.f};
void More(std::atomic<float>& Most, float Value) { if (Value > Most.load(std::memory_order_relaxed)) Most.store(Value, std::memory_order_relaxed); }

TAutoConsoleVariable<int32> CVarDust(TEXT("palm.Gait.Dust"), 1,
    TEXT("A shoe that stops him out of a run or turns him round raises a little dust, where the ground is dry. 0: none."));
TAutoConsoleVariable<int32> CVarGaitLog(TEXT("palm.Gait.Log"), 0,
    TEXT("1: a line PALM_GAIT step for every shoe that moves more than two centimetres while it bears weight, with when it began to and in how many pictures the grip had it."));
std::atomic<int32> GHeldShoes{0};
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
constexpr float MeasureMarch = 45.f;            // cm/s: a shoe that goes faster than this under a man who does not move walks on the spot

enum EMeasured { Walks, Jogs, Sprints, Stops, Turns, MeasuredNum };
const TCHAR* const MeasuredNames[MeasuredNum] = {TEXT("walk"), TEXT("jog"), TEXT("sprint"), TEXT("stop"), TEXT("turn")};

struct FMeasuredShoe
{
    FVector Last = FVector::ZeroVector, At = FVector::ZeroVector;
    float Floor = 0.f, Seconds = 0.f, Far = 0.f, Fastest = 0.f, Turned = 0.f, Speed = 0.f;
    bool bSeen = false, bDown = false, bKeys = true;
    float Went = -1.f;      // seconds after it came down
    int32 Seen = 0, Held = 0;
};
struct FMeasuredSums { int32 Steps = 0; float Sum = 0.f, Most = 0.f; };
struct FMeasured
{
    TWeakObjectPtr<const AGulfCharacter> Hero;
    FMeasuredShoe Shoes[2];
    FMeasuredSums Sums[MeasuredNum];
    FTransform World = FTransform::Identity;
    FVector Place = FVector::ZeroVector;
    float Yaw = 0.f, Held = 0.f, March = 0.f, Quiet = 0.f, Since = 0.f;
    float HeldAll = 0.f, MarchAll = 0.f, StoppedAfter = 0.f, StoppedMost = 0.f;
    float Speed = 0.f, Slows = 0.f, Fast = 0.f;     // cm/s, cm/s2, and the pace he had a moment ago
    int32 Blocks = 0, Dusts = 0;
    bool bHas = false;
};
FMeasured GMeasured;

void Say(FMeasured& M)
{
    FString Text;
    int32 Steps = 0;
    for (int32 I = 0; I < MeasuredNum; ++I)
    {
        const FMeasuredSums& S = M.Sums[I];
        Steps += S.Steps;
        if (S.Steps > 0) Text += FString::Printf(TEXT(" %s %d steps slide %.1f most %.1f |"), MeasuredNames[I], S.Steps, S.Sum / S.Steps, S.Most);
    }
    if (Steps > 0 || M.Blocks > 0)
        UE_LOG(LogPalmGait, Display, TEXT("PALM_GAIT%s blocked %d times %.1f s, feet went on for %.2f s in all, %.2f s at most (cm a shoe moves over the ground while it bears weight) lean back %.0f fore %.0f deg, kept %.0f gave %.0f cm, dust %d times, on=%d blocked=%d stop=%d weight=%d plant=%d"),
            *Text, M.Blocks, M.HeldAll, M.MarchAll, M.StoppedMost, GToldBack.exchange(0.f), GToldFore.exchange(0.f), GToldKept.exchange(0.f), GToldGave.exchange(0.f), M.Dusts,
            CVarGait.GetValueOnGameThread(), CVarBlocked.GetValueOnGameThread(), CVarStop.GetValueOnGameThread(), CVarWeight.GetValueOnGameThread(), CVarPlant.GetValueOnGameThread());
    for (FMeasuredSums& S : M.Sums) S = FMeasuredSums();
    M.HeldAll = M.MarchAll = M.StoppedMost = M.Since = 0.f;
    M.Blocks = M.Dusts = 0;
}
}

bool PalmGait::On() { return CVarGait.GetValueOnGameThread() != 0; }
bool PalmGait::Blocked() { return CVarGait.GetValueOnGameThread() != 0 && CVarBlocked.GetValueOnGameThread() != 0; }
bool PalmGait::Stop() { return CVarGait.GetValueOnGameThread() != 0 && CVarStop.GetValueOnGameThread() != 0; }
bool PalmGait::Weight() { return CVarGait.GetValueOnGameThread() != 0 && CVarWeight.GetValueOnGameThread() != 0; }
bool PalmGait::Plant() { return CVarGait.GetValueOnGameThread() != 0 && CVarPlant.GetValueOnGameThread() != 0; }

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

void PalmGait::Held(int32 Shoes) { GHeldShoes = Shoes; }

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

    // The bones are those of the last picture, so they belong to where he was then.
    const FTransform Then = M.World;
    M.World = Mesh->GetComponentTransform();
    const FVector Here = Hero.GetActorLocation(), Step = Here - M.Place;
    const float Yaw = float(Hero.GetActorRotation().Yaw), Turned = FMath::FindDeltaAngleDegrees(M.Yaw, Yaw);
    const bool bHad = M.bHas && Dt < .1f && Step.SizeSquared() < FMath::Square(150.);
    M.Place = Here; M.Yaw = Yaw; M.bHas = true;
    if (!bHad || !Move->IsMovingOnGround() || Hero.IsDead() || Hero.bIsCrouched || Hero.IsBoardWalking())
    {
        for (FMeasuredShoe& S : M.Shoes) S = FMeasuredShoe();
        M.Held = M.March = M.Slows = M.Speed = M.Fast = 0.f;
        return;
    }
    const float Speed = float(Step.Size2D()) / Dt;
    const bool bKeys = !Move->GetCurrentAcceleration().IsNearlyZero();
    M.Slows += ((M.Speed - Speed) / Dt - M.Slows) * (1.f - FMath::Exp(-Dt / .07f));
    M.Speed = Speed;
    M.Fast = FMath::Max(Speed, M.Fast - 500.f * Dt);
    float Fastest = 0.f;
    for (int32 I = 0; I < 2; ++I)
    {
        FMeasuredShoe& S = M.Shoes[I];
        const FVector At = Then.TransformPosition(Mesh->GetSocketTransform(Balls[I], RTS_Component).GetLocation());
        const float High = float(At.Z - Then.GetLocation().Z);
        const FVector Went = S.bSeen ? (At - S.Last) / Dt : FVector::ZeroVector;
        S.Floor = S.bSeen ? FMath::Min(S.Floor + 6.f * Dt, High) : High;
        S.Last = At;
        S.Speed = float(Went.Size2D());
        // One that skims over the ground on its way forward does not bear anything.
        const bool bDown = S.bSeen && High < S.Floor + MeasureDown && FMath::Abs(Went.Z) < MeasureFalls && S.Speed < (S.bDown ? MeasureSkims : MeasureLands);
        S.bSeen = true;
        if (bDown && !S.bDown && M.Fast > DustPace && (M.Slows > DustSlows || FMath::Abs(Turned) / Dt > DustRate) && PalmGait::Weight() && CVarDust.GetValueOnGameThread() != 0
            && Raise(Hero, FVector(At.X, At.Y, Then.GetLocation().Z), Step.SizeSquared2D() > 1. ? Step.GetSafeNormal2D() : Hero.GetActorForwardVector(), FMath::Clamp(M.Fast / 690.f, .5f, 1.f))) ++M.Dusts;
        if (bDown && !S.bDown) { S.At = At; S.Seconds = S.Far = S.Fastest = S.Turned = 0.f; S.Went = -1.f; S.Seen = S.Held = 0; S.bKeys = true; }
        if (bDown)
        {
            S.Seconds += Dt;
            S.Far = FMath::Max(S.Far, float(FVector::Dist2D(At, S.At)));
            S.Fastest = FMath::Max(S.Fastest, Speed);
            S.Turned += FMath::Abs(Turned);
            S.bKeys &= bKeys;
            ++S.Seen;
            S.Held += (GHeldShoes >> I) & 1;
            if (S.Went < 0.f && S.Far > 1.f) S.Went = S.Seconds;
        }
        else if (S.bDown && S.Seconds >= MeasureLeast && S.Fastest > 40.f)
        {
            FMeasuredSums& Of = M.Sums[S.Turned > 40.f ? Turns : !S.bKeys ? Stops : S.Fastest > 430.f ? Sprints : S.Fastest > 165.f ? Jogs : Walks];
            ++Of.Steps;
            if (S.Far > 2.f && CVarGaitLog.GetValueOnGameThread() != 0)
            {
                const UPalmMotionAnimInstance* const Anim = Cast<UPalmMotionAnimInstance>(Mesh->GetAnimInstance());
                UE_LOG(LogPalmGait, Display, TEXT("PALM_GAIT step %s of a %s: %.2f s on the ground, moved %.1f cm from %.2f s on, the grip had it in %d of %d pictures (%s, %.0f cm/s)"), I == 0 ? TEXT("left") : TEXT("right"),
                    MeasuredNames[int32(&Of - M.Sums)], S.Seconds, S.Far, S.Went, S.Held, S.Seen, Anim ? *Anim->LeadRole.ToString() : TEXT("-"), Speed);
            }
            Of.Sum += S.Far;
            Of.Most = FMath::Max(Of.Most, S.Far);
        }
        S.bDown = bDown;
        Fastest = FMath::Max(Fastest, S.Speed);
    }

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
