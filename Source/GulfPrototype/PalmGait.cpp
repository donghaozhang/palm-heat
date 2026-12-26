#include "PalmGait.h"
#include "Components/CapsuleComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkinnedAsset.h"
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
#include "ReferenceSkeleton.h"
#include <atomic>
#include <limits>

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
void DrawnTurned(IConsoleVariable* Variable);
TAutoConsoleVariable<int32> CVarGaitLog(TEXT("palm.Gait.Log"), 0,
    TEXT("1: a line PALM_GAIT step for every shoe that moves more than four centimetres while it bears weight, with when it began to, in how many pictures the grip had it and what it did with it then, and a line PALM_GAIT sole for every sole that is dragged as far over the ground, as it is drawn. 2: more than two."),
    FConsoleVariableDelegate::CreateStatic(&DrawnTurned));
TAutoConsoleVariable<int32> CVarShown(TEXT("palm.Gait.Shown"), 0,
    TEXT("1: a line PALM_SHOWN for every picture, with his bones as they are drawn in it, the ground under his shoes and what the grip and the measure say of them, and a line PALM_GAIT count and PALM_GAIT sole for every step. 0: none, and nothing listens."),
    FConsoleVariableDelegate::CreateStatic(&DrawnTurned));
bool GShows = false;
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

template <typename FStep> EMeasured Kind(const FStep& S) { return S.bReels ? Reels : S.Turned > 40.f ? Turns : !S.bKeys ? Stops : S.Fastest > 430.f ? Sprints : S.Fastest > 165.f ? Jogs : Walks; }

void Count(FMeasuredSums& Of, float Far)
{
    ++Of.Steps;
    Of.Sum += Far;
    Of.Most = FMath::Max(Of.Most, Far);
}

// ---- the soles as they are drawn, with palm.Gait.Log or palm.Gait.Shown
// The measure above goes by the ball of a shoe that already bears him. This one goes by eight places of the sole and the ground under them, whatever the shoe does: it sees one that still runs on when it touches, one that has only its heel or its
// tip on the ground, one that shifts while he hardly moves, and the two he stands on in the end.
struct FSolePlace { double Fore, In, Up; bool bToes; };
constexpr FSolePlace SolePlaces[] = {{-6.5, -.5, -.2, false}, {-3.5, 3.5, -.2, false}, {-1.5, -4.5, -.2, false}, {-2., 4.5, -.2, false}, {-.5, -6.5, -.2, false}, {4.5, 4., -.2, true}, {5.5, -5.5, -.1, true}, {8.5, 0., 1.3, true}};        // cm, of a shoe that stands: the first three from the ankle, the others from the ball
constexpr int32 SoleNum = UE_ARRAY_COUNT(SolePlaces), SoleHeels = 3, SoleTips = 5;
constexpr double SoleRests = .46, SoleStep = 3.;                // cm: so high it is drawn over the ground while he stands on it, and what is no slope between heel and ball, but an edge
constexpr double SoleNears[2] = {.3, 1.};                       // so far over that a place still counts as on the ground: what is sure, and what the eye takes for it
constexpr float SoleStill = 15.f, SoleHip = 30.f;               // cm/s: it has come to rest, and he goes somewhere
constexpr float SoleFar = 4.f, SoleMore = .5f;                  // cm: far, and what is worth another step of a shoe that was counted when he had stopped

struct FSole
{
    FVector At[SoleNum];
    double Gap[SoleNum];
};
struct FSoleStep
{
    float Far = 0.f, Lands = 0.f, Leaves = 0.f, Heel = 0.f, Tip = 0.f;        // cm along the ground: in all, before it had come to rest, since it last had, and with nothing but its heel or its tip there
    float Fastest = 0.f, Turned = 0.f;
    int32 Seen = 0, Still = 0;
    double From = 0., To = 0.;
    bool bOn = false, bRested = false, bKeys = true, bReels = false, bTold = false;
};
struct FSoleSums { int32 Steps = 0, Over = 0; float Sum = 0.f, Most = 0.f; };

/** One picture more of one shoe. True: it has come off, and Over is what there was. */
bool FollowSole(FSoleStep& S, const FSole& Now, const FSole& Last, double Near, bool bSwings, float Dt, double Time, FSoleStep& Over)
{
    bool bOn = false, bHeel = false, bBall = false, bTip = false;
    double Least = 1.e9;
    for (int32 I = 0; I < SoleNum; ++I)
    {
        if (Now.Gap[I] > Near) continue;
        bOn = true;
        if (Last.Gap[I] > Near) continue;
        Least = FMath::Min(Least, FVector::Dist2D(Now.At[I], Last.At[I]));        // one that turns on a place of its own does not slide
        (I < SoleHeels ? bHeel : I < SoleTips ? bBall : bTip) = true;
    }
    if (S.bOn && !bOn)
    {
        Over = S;
        S = FSoleStep();
        return Over.Seen > 0 && (!Over.bTold || Over.Far > SoleMore);
    }
    if (!bOn) return false;
    if (!S.bOn)
    {
        S = FSoleStep();
        S.bOn = true;
        S.From = Time;
    }
    else
    {
        const float Went = bHeel || bBall || bTip ? float(Least) : 0.f;
        ++S.Seen;
        S.Still = Went < SoleStill * Dt ? S.Still + 1 : 0;
        if (!bSwings)
        {
            S.Far += Went;
            S.Leaves += Went;
            if (!S.bRested) S.Lands += Went;
            if (!bBall && !bTip) S.Heel += Went;
            if (!bBall && !bHeel) S.Tip += Went;
        }
        if (S.Still > 1)
        {
            S.bRested = true;
            S.Leaves = 0.f;
        }
    }
    S.To = Time;
    return false;
}

struct
{
    FSole Soles[2], Last[2];
    FSoleStep Steps[2][2];                          // by shoe and by how near
    FSoleSums Sums[2][MeasuredNum];
    FVector In[2][SoleNum];                         // in the space of the foot and of the toes
    TWeakObjectPtr<const USkinnedAsset> Asset;
    FVector Hip = FVector::ZeroVector, Feet[2] = {FVector::ZeroVector, FVector::ZeroVector};
    double Time = 0.;
    float Yaw = 0.f;
    bool bHas = false;
} GSoles;

void CountSole(int32 Side, int32 Near, const FSoleStep& S)
{
    const EMeasured Went = Kind(S);
    FSoleSums& Of = GSoles.Sums[Near][Went];
    ++Of.Steps;
    Of.Over += S.Far > SoleFar ? 1 : 0;
    Of.Sum += S.Far;
    Of.Most = FMath::Max(Of.Most, S.Far);
    const int32 Log = CVarGaitLog.GetValueOnGameThread();
    if (GShows || (Log != 0 && S.Far > (Log > 1 ? .5f * SoleFar : SoleFar)))
        UE_LOG(LogPalmGait, Display, TEXT("PALM_GAIT sole %s %s near=%.1f from=%.4f to=%.4f far=%.2f lands=%.2f leaves=%.2f heel=%.2f tip=%.2f"), Side == 0 ? TEXT("left") : TEXT("right"), MeasuredNames[Went], SoleNears[Near], S.From, S.To, S.Far, S.Lands, S.bRested ? S.Leaves : 0.f, S.Heel, S.Tip);
}

/** He has stopped, and the shoes he stands on do not come off for as long as he stays: they count now. */
void SettleSoles()
{
    for (int32 Side = 0; Side < 2; ++Side)
        for (int32 Near = 0; Near < 2; ++Near)
        {
            FSoleStep& S = GSoles.Steps[Side][Near];
            if (!S.bOn || S.Seen == 0 || (S.bTold && S.Far <= SoleMore)) continue;
            CountSole(Side, Near, S);
            const double Time = S.To;
            S = FSoleStep();
            S.bOn = S.bRested = S.bTold = true;
            S.From = S.To = Time;
        }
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
    // sole and near: the soles as they are drawn, what is on the ground for sure and what is within a centimetre of it, steps/mean/most/over four centimetres.
    for (int32 Near = 0; Near < 2; ++Near)
        for (int32 I = 0, Any = 0; I < MeasuredNum; ++I)
        {
            FSoleSums& S = GSoles.Sums[Near][I];
            if (S.Steps == 0) continue;
            if (Any++ == 0) Crude += Near == 0 ? TEXT(" | sole") : TEXT(" | near");
            Crude += FString::Printf(TEXT(" %s:%d/%.2f/%.1f/%d"), MeasuredNames[I], S.Steps, S.Sum / S.Steps, S.Most, S.Over);
            Steps += S.Steps;
            S = FSoleSums();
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

// ---- what is drawn, when all of a picture is done. While palm.Gait.Shown and palm.Gait.Log are 0 nothing listens.
constexpr double DrawnHeel = 5.5, DrawnUp = 45., DrawnDown = 120.;       // cm: the heel behind the ankle, and from where to where the ground is looked for
FDelegateHandle GDrawnTick;
TWeakObjectPtr<const APalmVehicle> GDrawnCar;

/** Where the places of the sole are in the space of the foot and of the toes, from the pose the mesh was made in. */
bool FindSoles(const USkinnedMeshComponent& Mesh)
{
    const USkinnedAsset* const Asset = Mesh.GetSkinnedAsset();
    if (!Asset) return false;
    if (GSoles.Asset.Get() == Asset) return true;
    const FReferenceSkeleton& Bones = Asset->GetRefSkeleton();
    const auto At = [&Bones](int32 Bone)
    {
        FTransform T = Bones.GetRefBonePose()[Bone];
        for (int32 Up = Bones.GetParentIndex(Bone); Up != INDEX_NONE; Up = Bones.GetParentIndex(Up)) T *= Bones.GetRefBonePose()[Up];
        return T;
    };
    static const FName Feet[2] = {TEXT("foot_l"), TEXT("foot_r")}, Balls[2] = {TEXT("ball_l"), TEXT("ball_r")};
    FTransform Foot[2], Ball[2];
    for (int32 Side = 0; Side < 2; ++Side)
    {
        const int32 F = Bones.FindBoneIndex(Feet[Side]), B = Bones.FindBoneIndex(Balls[Side]);
        if (F == INDEX_NONE || B == INDEX_NONE) return false;
        Foot[Side] = At(F);
        Ball[Side] = At(B);
    }
    for (int32 Side = 0; Side < 2; ++Side)
    {
        const FVector A = Foot[Side].GetLocation(), B = Ball[Side].GetLocation(), Fore = (B - A).GetSafeNormal2D();
        FVector In(-Fore.Y, Fore.X, 0.);
        if (FVector::DotProduct(In, Foot[1 - Side].GetLocation() - A) < 0.) In *= -1.;
        for (int32 I = 0; I < SoleNum; ++I)
        {
            const FSolePlace& Place = SolePlaces[I];
            const FVector From = I < SoleHeels ? A : B, There(FVector(From.X, From.Y, Place.Up) + Fore * Place.Fore + In * Place.In);
            GSoles.In[Side][I] = (Place.bToes ? Ball : Foot)[Side].InverseTransformPosition(There);
        }
    }
    GSoles.Asset = Asset;
    return true;
}

/** Floor: under the heel and the ball of each shoe. */
void MeasureSoles(const AGulfCharacter& Hero, const FTransform (&Feet)[2], const FTransform (&Balls)[2], const FVector& Hip, const double (&Floor)[4], float Speed, bool bKeys, float Dt, double Time)
{
    auto& All = GSoles;
    const float Yaw = float(Hero.GetActorRotation().Yaw), Turned = FMath::Abs(FMath::FindDeltaAngleDegrees(All.Yaw, Yaw));
    const FVector Went = Hip - All.Hip;
    const bool bCut = !All.bHas || Dt > .2f || Time - All.Time > .2 || Went.Size2D() > FMath::Max(60., 2.5 * Speed * Dt), bReels = PalmStagger::Holds(Hero);
    for (int32 Side = 0; Side < 2; ++Side)
    {
        const FVector Foot = Feet[Side].GetLocation(), Ball = Balls[Side].GetLocation(), Back = (Foot - Ball).GetSafeNormal2D(), Heel = Foot + Back * DrawnHeel, Along(Ball.X - Heel.X, Ball.Y - Heel.Y, 0.);
        const double A = FMath::IsNaN(Floor[2 * Side]) ? Floor[2 * Side + 1] : Floor[2 * Side], B = FMath::IsNaN(Floor[2 * Side + 1]) ? A : Floor[2 * Side + 1];
        FSole& Now = All.Soles[Side];
        for (int32 I = 0; I < SoleNum; ++I)
        {
            Now.At[I] = (SolePlaces[I].bToes ? Balls : Feet)[Side].TransformPosition(All.In[Side][I]);
            const double Share = FVector::DotProduct(Now.At[I] - Heel, Along) / FMath::Max(1., Along.SizeSquared()), Ground = FMath::Abs(A - B) < SoleStep ? A + (B - A) * Share : Share < .5 ? A : B;
            Now.Gap[I] = FMath::IsNaN(A) ? 100. : Now.At[I].Z - Ground - SoleRests;
        }
        const FVector Goes = Foot - All.Feet[Side];
        const bool bSwings = Went.Size2D() > SoleHip * Dt && FVector::DotProduct(Goes, Went.GetSafeNormal2D()) > Went.Size2D();        // it overtakes him: in the air, however low
        for (int32 Near = 0; Near < 2; ++Near)
        {
            FSoleStep& S = All.Steps[Side][Near];
            FSoleStep Over;
            if (bCut)
            {
                if (S.bOn && S.Seen > 0 && (!S.bTold || S.Far > SoleMore)) CountSole(Side, Near, S);
                S = FSoleStep();
                All.Last[Side] = Now;
            }
            if (FollowSole(S, Now, All.Last[Side], SoleNears[Near], bSwings, Dt, Time, Over)) CountSole(Side, Near, Over);
            S.Fastest = FMath::Max(S.Fastest, Speed);
            S.Turned += bCut ? 0.f : Turned;
            S.bKeys &= bKeys || S.bTold;        // what comes after he had stopped is no stop any more
            S.bReels |= bReels;
        }
        All.Last[Side] = Now;
        All.Feet[Side] = Foot;
    }
    All.Hip = Hip;
    All.Yaw = Yaw;
    All.Time = Time;
    All.bHas = true;
}

/** The pose, the capsule and the car are where they will be in this picture. */
void Drawn(UWorld* World, ELevelTick, float Dt)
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
        GSoles.bHas = false;
        if (!GShows) return;
        if (!GDrawnCar.IsValid() || GDrawnCar->GetDriverCharacter() != Hero)
        {
            GDrawnCar = nullptr;
            for (TActorIterator<APalmVehicle> It(World); It && !GDrawnCar.IsValid(); ++It)
                if (It->GetDriverCharacter() == Hero) GDrawnCar = *It;
        }
        if (const APalmVehicle* const Car = GDrawnCar.Get())
        {
            const FPalmCarLook Look = UPalmCarSignals::LookOf(*Car);
            Mesh = Look.Rider;
            Speed = FMath::Abs(Look.Speed);
            Query.AddIgnoredActor(Car);
        }
    }
    if (!Mesh) return;

    static const TCHAR* const Wholes[6] = {TEXT("foot_l"), TEXT("ball_l"), TEXT("foot_r"), TEXT("ball_r"), TEXT("pelvis"), TEXT("head")};
    FTransform Bones[6];
    for (int32 I = 0; I < 6; ++I) Bones[I] = Mesh->GetSocketTransform(Wholes[I], RTS_World);
    double Floor[4];
    for (int32 I = 0; I < 4; ++I)
    {
        const FVector Bone = Bones[I].GetLocation(), At = Bone + (I % 2 == 0 ? (Bone - Bones[I + 1].GetLocation()).GetSafeNormal2D() * DrawnHeel : FVector::ZeroVector);
        FHitResult Hit;
        const bool bHit = World->LineTraceSingleByChannel(Hit, At + FVector(0., 0., DrawnUp), At - FVector(0., 0., DrawnDown), ECC_Pawn, Query) && !Hit.bStartPenetrating;
        Floor[I] = bHit ? Hit.ImpactPoint.Z : std::numeric_limits<double>::quiet_NaN();
    }
    const UCharacterMovementComponent* const Move = Hero->GetCharacterMovement();
    const bool bKeys = Move && !Move->GetCurrentAcceleration().IsNearlyZero();
    if (!bRides && FindSoles(*Mesh))
    {
        const FTransform Feet[2] = {Bones[0], Bones[2]}, Balls[2] = {Bones[1], Bones[3]};
        MeasureSoles(*Hero, Feet, Balls, Bones[4].GetLocation(), Floor, Speed, bKeys, Dt, World->GetTimeSeconds());
    }
    if (!GShows) return;

    static const TCHAR* const Places[6] = {TEXT("calf_l"), TEXT("calf_r"), TEXT("lowerarm_l"), TEXT("lowerarm_r"), TEXT("hand_l"), TEXT("hand_r")};
    FString Text;
    for (int32 I = 0; I < 6; ++I)
    {
        const FVector At = Bones[I].GetLocation();
        const FQuat Q = Bones[I].GetRotation();
        Text += FString::Printf(TEXT(" %s=%.3f,%.3f,%.3f,%.5f,%.5f,%.5f,%.5f"), Wholes[I], At.X, At.Y, At.Z, Q.X, Q.Y, Q.Z, Q.W);
    }
    for (const TCHAR* const Name : Places)
    {
        const FVector At = Mesh->GetSocketTransform(Name, RTS_World).GetLocation();
        Text += FString::Printf(TEXT(" %s=%.3f,%.3f,%.3f"), Name, At.X, At.Y, At.Z);
    }
    for (int32 I = 0; I < 4; ++I)
    {
        Text += I == 0 ? TEXT(" floor=") : TEXT(",");
        Text += FMath::IsNaN(Floor[I]) ? FString(TEXT("nan")) : FString::Printf(TEXT("%.3f"), Floor[I]);
    }
    UE_LOG(LogPalmGait, Display, TEXT("PALM_SHOWN f=%llu t=%.4f dt=%.4f who=%s%s speed=%.1f keys=%d lock=%d/%d new=%d/%d crude=%d/%d of=%d kept=%.1f/%.1f"), uint64(GFrameCounter), World->GetTimeSeconds(), Dt,
        bRides ? TEXT("rider") : TEXT("hero"), *Text, Speed, bKeys ? 1 : 0, GHeldShoes[0].State.load(), GHeldShoes[1].State.load(), M.Shoes[0].bDown ? 1 : 0, M.Shoes[1].bDown ? 1 : 0,
        M.Crude[0].bDown ? 1 : 0, M.Crude[1].bDown ? 1 : 0, M.bThis ? 0 : 1, GHeldShoes[0].Kept.load(), GHeldShoes[1].Kept.load());
}

void DrawnTurned(IConsoleVariable*)
{
    GShows = CVarShown.GetValueOnGameThread() != 0;
    const bool bWants = GShows || CVarGaitLog.GetValueOnGameThread() != 0;
    if (bWants == GDrawnTick.IsValid()) return;
    if (bWants) GDrawnTick = FWorldDelegates::OnWorldPostActorTick.AddStatic(&Drawn);
    else
    {
        FWorldDelegates::OnWorldPostActorTick.Remove(GDrawnTick);
        GDrawnTick.Reset();
        GSoles.bHas = false;
    }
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
    const bool bStopped = M.Quiet > .7f && M.Quiet - Dt <= .7f;
    if (bStopped) SettleSoles();
    if (bStopped || M.Since > 15.f) Say(M);
}
