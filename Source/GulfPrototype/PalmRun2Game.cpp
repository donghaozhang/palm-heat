#include "PalmRun2Game.h"
#include "PalmRun2B.h"
#include "PalmGait.h"
#include "PalmMotion.h"
#include "PalmWeaponCarry.h"
#include "GulfCharacter.h"
#include "Animation/AnimNodeBase.h"
#include "BonePose.h"
#include "BoneContainer.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include <atomic>

namespace
{
int32 GPalmRun2Game = 0;
FAutoConsoleVariableRef CVarPalmRun2Game(TEXT("palm.Run2Game"), GPalmRun2Game,
    TEXT("RUN2 sprint 2 in the game itself: bits 1 the kerb and the diagonals (the model keeps serving while his way bends), 2 the lean into a turn, ")
    TEXT("4 the aim and the crouch pressed in a sprint (the limit comes down at the braking rate), 8 a wall (the pose goes out slowly, the trunk rocks back), ")
    TEXT("16 with 4: under the aim the model's hips and legs go on braking while the limit comes down. ")
    TEXT("0 = off. Start: [PalmRun2Game] Run2Game=, -PalmRun2Game=."));

struct FRun2GameValues
{
    float BendAngle = 38.f, BendMost = 80.f, BendGrace = .30f;
    float BankPerRate = .042f, BankMost = 11.f, BankIn = 7.f, BankOut = 5.f, BankFrom = 300.f, BankShift = .7f, BankHead = .4f;
    float DropFrom = 420.f, DropRate = 1300.f, DropMost = .60f;
    float WallFrom = 300.f, WallForget = 2000.f, WallShare = .35f, WallLoss = 5000.f, WallOut = .12f, WallSteps = 0.f, WallRock = 10.f, WallIn = .07f, WallHold = .05f, WallBack = .40f, WallHead = .5f;

    float MeetFrom = 400.f, MeetForget = 1000.f, MeetTouch = 10.f, MeetLook = .13f, MeetNear = 12.f, MeetHead = .78f, MeetShare = .5f, MeetIn = .10f, MeetDrop = .15f, MeetLift = 25.f, MeetHandZ = 128.f, MeetHandOut = 32.f, MeetReach = 45.f;
    float MeetHold = .30f, MeetEnd = .58f, MeetLean = 2.f, MeetSettle = .50f, MeetLeanIn = 5.f, MeetStand = 150.f, MeetDead = .92f, MeetLeave = 160.f, MeetLeaveOut = .12f, MeetBodyIn = .07f, MeetChest = 15.f, MeetRock = 9.f, MeetRockBody = 13.f, MeetDip = 8.f, MeetBack = 5.f, MeetBackBody = 11.f;
    float MeetNod = 12.f, MeetStep = .13f, MeetStagger = 36.f, HoldRock = 7.f, HoldNear = 14.f, MeetBodyOut = 13.f, MeetBodyDeep = 13.f;
    float LandFrom = 400.f, LandKeep = .36f, LandIn = .07f, LandDown = .07f, LandUp = .30f, LandDip = 8.f, LandLean = 7.f, LandArms = 10.f;
    float TurnFrom = 150.f, TurnFull = 250.f, TurnIn = 9.f, TurnOut = 5.f, TurnBank = 20.f, TurnBankMore = .9f, TurnArms = 22.f, TurnDrop = 5.f, TurnTrack = .3f, TurnTip = .8f, TurnGrace = .9f, TurnSpeed = 300.f;
    float PivotAngle = 60.f, PivotMostAngle = 150.f, PivotView = 120.f, PivotSpeed = 230.f, PivotRate = 2600.f, PivotMost = .8f, PivotFrom = 450.f;

    float ReachShare = 1.25f, ReachMargin = 60.f, MeetIdleStill = 40.f;
    float MeetWill = .30f, WillShare = 1.25f, WillSlack = 6.f, WillAlong = .5f;
    float MeetIdleKeys = .20f, MeetIdleFace = .7f;
    float WalkerRock = 20.f, WalkerBack = 14.f, WalkerHoldRock = 10.f, HoldBack = 14.f, WalkerLean = 12.f, WalkerAside = 8.f;
    float PlantFrom = .35f, PlantIn = 45.f, PlantAhead = 20.f, PlantMost = .32f, PlantReach = 56.f, PlantDrop = 12.f, PlantHurry = 7.f, PlantOuter = 24.f, PlantLean = 8.f, PlantUnder = 600.f, PivotSwing = 45.f;
};
FRun2GameValues GRun2GameV;
bool GRun2GameWasRead = false;

void Run2GameRead()
{
    GRun2GameWasRead = true;
    GRun2GameV = FRun2GameValues();
    FConfigFile Ini;
    Ini.Read(FPaths::ProjectConfigDir() / TEXT("DefaultPalmRun2Game.ini"));
    const TCHAR* S = TEXT("PalmRun2Game");
#define GAME(N) Ini.GetFloat(S, TEXT(#N), GRun2GameV.N)
    GAME(BendAngle); GAME(BendMost); GAME(BendGrace);
    GAME(BankPerRate); GAME(BankMost); GAME(BankIn); GAME(BankOut); GAME(BankFrom); GAME(BankShift); GAME(BankHead);
    GAME(DropFrom); GAME(DropRate); GAME(DropMost);
    GAME(WallFrom); GAME(WallForget); GAME(WallShare); GAME(WallLoss); GAME(WallOut); GAME(WallSteps); GAME(WallRock); GAME(WallIn); GAME(WallHold); GAME(WallBack); GAME(WallHead);

    GAME(MeetFrom); GAME(MeetForget); GAME(MeetTouch); GAME(MeetLook); GAME(MeetNear); GAME(MeetHead); GAME(MeetShare); GAME(MeetIn); GAME(MeetDrop); GAME(MeetLift); GAME(MeetHandZ); GAME(MeetHandOut); GAME(MeetReach);
    GAME(MeetHold); GAME(MeetEnd); GAME(MeetLean); GAME(MeetSettle); GAME(MeetLeanIn); GAME(MeetStand); GAME(MeetDead); GAME(MeetLeave); GAME(MeetLeaveOut); GAME(MeetBodyIn); GAME(MeetChest); GAME(MeetRock); GAME(MeetRockBody); GAME(MeetDip); GAME(MeetBack); GAME(MeetBackBody);
    GAME(MeetNod); GAME(MeetStep); GAME(MeetStagger); GAME(HoldRock); GAME(HoldNear); GAME(MeetBodyOut); GAME(MeetBodyDeep);
    GAME(LandFrom); GAME(LandKeep); GAME(LandIn); GAME(LandDown); GAME(LandUp); GAME(LandDip); GAME(LandLean); GAME(LandArms);
    GAME(TurnFrom); GAME(TurnFull); GAME(TurnIn); GAME(TurnOut); GAME(TurnBank); GAME(TurnBankMore); GAME(TurnArms); GAME(TurnDrop); GAME(TurnTrack); GAME(TurnTip); GAME(TurnGrace); GAME(TurnSpeed);
    GAME(PivotAngle); GAME(PivotMostAngle); GAME(PivotView); GAME(PivotSpeed); GAME(PivotRate); GAME(PivotMost); GAME(PivotFrom);
    GAME(ReachShare); GAME(ReachMargin); GAME(MeetIdleStill);
    GAME(MeetWill); GAME(WillShare); GAME(WillSlack); GAME(WillAlong);
    GAME(MeetIdleKeys); GAME(MeetIdleFace); GAME(WalkerRock); GAME(WalkerBack); GAME(WalkerHoldRock); GAME(HoldBack);
    GAME(PlantFrom); GAME(PlantIn); GAME(PlantMost); GAME(PlantReach); GAME(PlantDrop); GAME(PlantHurry); GAME(PlantOuter); GAME(PivotSwing);
    GAME(PlantAhead); GAME(PlantLean); GAME(PlantUnder); GAME(WalkerLean); GAME(WalkerAside);
    GRun2GameV.ReachShare = FMath::Clamp(GRun2GameV.ReachShare, 1.f, 3.f); GRun2GameV.ReachMargin = FMath::Clamp(GRun2GameV.ReachMargin, 0.f, 250.f);
#undef GAME
    GRun2GameV.MeetIn = FMath::Max(GRun2GameV.MeetIn, .01f); GRun2GameV.MeetDrop = FMath::Max(GRun2GameV.MeetDrop, .01f); GRun2GameV.MeetLeaveOut = FMath::Max(GRun2GameV.MeetLeaveOut, .01f);
    GRun2GameV.MeetBodyIn = FMath::Max(GRun2GameV.MeetBodyIn, .01f); GRun2GameV.MeetStep = FMath::Max(GRun2GameV.MeetStep, .01f); GRun2GameV.MeetHold = FMath::Max(GRun2GameV.MeetHold, .05f);
    GRun2GameV.MeetEnd = FMath::Max(GRun2GameV.MeetEnd, GRun2GameV.MeetHold + .05f); GRun2GameV.MeetShare = FMath::Clamp(GRun2GameV.MeetShare, .05f, .9f); GRun2GameV.MeetLift = FMath::Clamp(GRun2GameV.MeetLift, 0.f, 40.f);
    GRun2GameV.LandIn = FMath::Max(GRun2GameV.LandIn, .01f); GRun2GameV.LandDown = FMath::Max(GRun2GameV.LandDown, .01f); GRun2GameV.LandUp = FMath::Max(GRun2GameV.LandUp, .01f);
    GRun2GameV.TurnFull = FMath::Max(GRun2GameV.TurnFull, GRun2GameV.TurnFrom + 1.f); GRun2GameV.TurnBank = FMath::Clamp(GRun2GameV.TurnBank, 0.f, 35.f); GRun2GameV.PivotRate = FMath::Max(GRun2GameV.PivotRate, 100.f);
    GRun2GameV.BendAngle = FMath::Clamp(GRun2GameV.BendAngle, 0.f, 89.f);
    GRun2GameV.BendMost = FMath::Clamp(GRun2GameV.BendMost, GRun2GameV.BendAngle, 120.f);
    GRun2GameV.BankMost = FMath::Clamp(GRun2GameV.BankMost, 0.f, 25.f);
    GRun2GameV.BankIn = FMath::Max(GRun2GameV.BankIn, .5f);
    GRun2GameV.BankOut = FMath::Max(GRun2GameV.BankOut, .5f);
    GRun2GameV.DropRate = FMath::Max(GRun2GameV.DropRate, 100.f);
    GRun2GameV.DropMost = FMath::Clamp(GRun2GameV.DropMost, .05f, 3.f);
    GRun2GameV.WallShare = FMath::Clamp(GRun2GameV.WallShare, .01f, .9f);
    GRun2GameV.WallOut = FMath::Clamp(GRun2GameV.WallOut, .01f, 1.f);
    GRun2GameV.WallIn = FMath::Max(GRun2GameV.WallIn, .01f);
    GRun2GameV.WallHold = FMath::Max(GRun2GameV.WallHold, 0.f);
    GRun2GameV.WallBack = FMath::Max(GRun2GameV.WallBack, .01f);
}

void Run2GameStart()
{
    if (GRun2GameWasRead) return;
    Run2GameRead();
    FConfigFile Ini;
    Ini.Read(FPaths::ProjectConfigDir() / TEXT("DefaultPalmRun2Game.ini"));
    const TCHAR* From = TEXT("code");
    int32 Value = 0, Wanted = 0;
    if (Ini.GetInt(TEXT("PalmRun2Game"), TEXT("Run2Game"), Wanted)) { Value = Wanted; From = TEXT("config"); }
    if (FParse::Value(FCommandLine::Get(), TEXT("-PalmRun2Game="), Wanted)) { Value = Wanted; From = TEXT("command-line"); }
    GPalmRun2Game = Value;
    UE_LOG(LogTemp, Display, TEXT("PALM_RUN2GAME start value=%d from=%s bend=%.0f/%.0f deg %.2f s bank=%.3f most %.0f drop=%.0f cm/s2 from %.0f wall: share %.2f loss %.0f out %.2f rock %.0f"),
        Value, From, GRun2GameV.BendAngle, GRun2GameV.BendMost, GRun2GameV.BendGrace, GRun2GameV.BankPerRate, GRun2GameV.BankMost, GRun2GameV.DropRate, GRun2GameV.DropFrom, GRun2GameV.WallShare, GRun2GameV.WallLoss,
        GRun2GameV.WallOut, GRun2GameV.WallRock);
    UE_LOG(LogTemp, Display, TEXT("PALM_RUN2GAME2 start bits: 32 meet=%d 64 land=%d 128 turn=%d 256 pivot=%d 512 aim=%d | meet from %.0f look %.2f s head %.2f end %.2f rock %.0f|%.0f | land from %.0f dip %.0f | turn %.0f..%.0f deg/s bank %.0f | pivot %.0f deg to %.0f cm/s"),
        (Value & 32) != 0, (Value & 64) != 0, (Value & 128) != 0, (Value & 256) != 0, (Value & 512) != 0, GRun2GameV.MeetFrom, GRun2GameV.MeetLook, GRun2GameV.MeetHead, GRun2GameV.MeetEnd, GRun2GameV.MeetRock, GRun2GameV.MeetRockBody,
        GRun2GameV.LandFrom, GRun2GameV.LandDip, GRun2GameV.TurnFrom, GRun2GameV.TurnFull, GRun2GameV.TurnBank, GRun2GameV.PivotAngle, GRun2GameV.PivotSpeed);
}

FAutoConsoleCommand CmdPalmRun2GameReload(TEXT("palm.Run2Game.Reload"), TEXT("RUN2 sprint 2 in the game: read the numbers of Config/DefaultPalmRun2Game.ini again."),
    FConsoleCommandDelegate::CreateLambda([] { Run2GameRead(); }));

struct FRun2GameState
{
    TWeakObjectPtr<AGulfCharacter> Hero;

    float Outside = 0.f;
    bool bServed = false;
    bool bKept = false;
    bool bLetGo = false;
    int32 KeptFrames = 0;
    float KeptMost = 0.f;

    float LastYaw = 0.f, Bank = 0.f;
    bool bHadYaw = false;

    bool bAim = false, bCrouch = false;
    float AimMine = 0.f, AimTheirs = 0.f, AimSeconds = 0.f, CrouchMine = 0.f, CrouchTheirs = 0.f, CrouchSeconds = 0.f;

    float Was = 0.f, Peak = 0.f, WallLeft = 0.f, WallTotal = 0.f;
};
FRun2GameState GRun2GameS;

std::atomic<float> GRun2GameBank{0.f};
std::atomic<float> GRun2GameRock{0.f};
std::atomic<bool> GRun2GameWall{false};
std::atomic<bool> GRun2GameLegs{false};

void Run2GameEndCrouch(FRun2GameState& S)
{
    if (!S.bCrouch) return;
    if (AGulfCharacter* Hero = S.Hero.Get())
        if (UCharacterMovementComponent* Move = Hero->GetCharacterMovement())
            if (FMath::IsNearlyEqual(Move->MaxWalkSpeedCrouched, S.CrouchMine, .01f)) Move->MaxWalkSpeedCrouched = S.CrouchTheirs;
    S.bCrouch = false;
}
}

namespace
{
int32 Run2Game3Why();
struct FRun2Game2State
{
    TWeakObjectPtr<AGulfCharacter> Hero;

    float Arms = 0.f, MeetT = -1.f, Out = 0.f, SeenAgo = 10.f, Hold = 0.f, Had = 0.f, Stand = 0.f;
    bool bStood = false, bHadPlace = false, bDead = false, bWasDrop = false;
    FVector Place = FVector::ZeroVector;
    float WasWent = 0.f, AimGrace = 0.f, Rel = 0.f, PushE = 0.f;
    int32 Kind = 0, Serial = 0;
    bool bLeaving = false;
    FVector Dir = FVector::ZeroVector, Normal = FVector::ZeroVector;
    FVector Palm[2] = { FVector::ZeroVector, FVector::ZeroVector }, PalmN[2] = { FVector::ZeroVector, FVector::ZeroVector }, PalmLocal[2] = { FVector::ZeroVector, FVector::ZeroVector };
    bool bPalm[2] = { false, false };
    TWeakObjectPtr<AActor> Thing;

    bool bWasFalling = false;
    float LandT = -1.f;

    float Turn = 0.f, TurnKept = 0.f;
    bool bServed = false;
    bool bPivot = false, bHadView = false;
    float PivotMine = 0.f, PivotTheirs = 0.f, PivotT = 0.f, LastView = 0.f;

    bool bStill = false;
    bool bAtThing = false;
    float AtThingT = 0.f, StillT = 0.f;
    int32 StillFrames = 0;

    float TurnSide = 0.f, Swing = 0.f, ServedAgo = 10.f;
    float WalkerSide = 1.f;
    float Goes = 0.f;               // 1: nobody has stopped him, he runs on past the person

    double TickAt = -1.;
    float WillAgo = 10.f, LastDt = 0.f;
    int32 WillFrames = 100;
    bool bPlaced = false;

    float Scale = 1.f;              // palm.Gait.Blocked: how hard he came, 1 a sprint
    float Met = 0.f;                // cm/s he had
    float Keep = 0.f, Stay = 0.f, StayYaw = 0.f, PushT = 0.f;
    int32 KeepSide = 1;
    bool bLow = false;              // lower than his chest: both hands go on top of it
    bool bFresh = false;            // he stood already when he began to push
};
FRun2Game2State GRun2Game2S;

constexpr float GaitMeetFrom = 100.f;       // cm/s: from here on he meets what is in his way, in a stroll as well
constexpr float GaitOneHand = 230.f;        // slower than this one hand is enough for a wall, and none goes up for a person
constexpr float GaitSoon = .20f, GaitGoes = .6f, GaitGoesHold = .15f, GaitGoesEnd = .40f, GaitGoesEases = .65f;        // seconds before they touch; shares; seconds
constexpr float GaitLowTo = 126.f, GaitLowFrom = 66.f, GaitLowOut = 24.f, GaitLowBall = 5.f;      // cm over the ground, aside, and how thin a rail may be
constexpr float GaitPushes = .28f;          // seconds with the keys held and no way made: something is there, seen or not

bool Run2Game2Sweep(const AGulfCharacter& Hero, const FVector& Dir, float Length, float Lift, FHitResult& Hit)
{
    const UCapsuleComponent* Capsule = Hero.GetCapsuleComponent();
    const UWorld* World = Hero.GetWorld();
    if (!Capsule || !World || Length <= 1.f) return false;
    const float R = Capsule->GetScaledCapsuleRadius(), HH = Capsule->GetScaledCapsuleHalfHeight();
    FCollisionQueryParams Params(SCENE_QUERY_STAT(PalmRun2Meet), false, &Hero);
    FCollisionResponseParams Response;
    Capsule->InitSweepCollisionParams(Params, Response);
    Params.AddIgnoredActor(&Hero);
    const FVector From = Hero.GetActorLocation() + FVector(0., 0., Lift);
    return World->SweepSingleByChannel(Hit, From, From + Dir * Length, FQuat::Identity, Capsule->GetCollisionObjectType(),
        FCollisionShape::MakeCapsule(R * .9f, FMath::Max(HH - Lift, R)), Params, Response) && Hit.bBlockingHit && !Hit.bStartPenetrating;
}

/** It stands up before him: no stair and no kerb, which he walks up. */
bool Run2Game2Tall(const AGulfCharacter& Hero, const FVector& Dir, const FHitResult& Seen, float Had)
{
    if (Had < GaitOneHand && Cast<ACharacter>(Seen.GetActor())) return false;
    FHitResult Hit;
    return Run2Game2Sweep(Hero, Dir, float(Seen.Distance) + 14.f, 40.f, Hit);
}

/** A person he reaches in a moment. Whom he only follows is no reason to raise an arm yet. */
bool Run2Game2Soon(const FRun2Game2State& M, const FRun2GameValues& V, const FHitResult& Seen, float Had)
{
    const ACharacter* Body = Cast<ACharacter>(Seen.GetActor());
    if (!Body) return true;
    const float Closes = Had - float(FVector::DotProduct(Body->GetVelocity(), M.Dir));
    return float(Seen.Distance) <= FMath::Max(V.MeetTouch, Closes * GaitSoon);
}

void Run2Game2Palms(const AGulfCharacter& Hero, FRun2Game2State& M, const FRun2GameValues& V, float Distance)
{
    M.bPalm[0] = M.bPalm[1] = false;
    const UCapsuleComponent* Capsule = Hero.GetCapsuleComponent();
    const UWorld* World = Hero.GetWorld();
    if (!Capsule || !World || M.Normal.IsNearlyZero()) return;
    const float R = Capsule->GetScaledCapsuleRadius(), HH = Capsule->GetScaledCapsuleHalfHeight();
    FCollisionQueryParams Params(SCENE_QUERY_STAT(PalmRun2Palm), false, &Hero);
    FCollisionResponseParams Response;
    Capsule->InitSweepCollisionParams(Params, Response);
    Params.AddIgnoredActor(&Hero);
    const ECollisionChannel Channel = Capsule->GetCollisionObjectType();
    const FVector Fwd = -M.Normal, Right = FVector::CrossProduct(FVector::UpVector, Fwd);
    const FVector Feet = Hero.GetActorLocation() - FVector(0., 0., HH);
    const ACharacter* Body = Cast<ACharacter>(M.Thing.Get());
    const float Far = Distance + R + V.MeetReach;
    if (Body)
    {

        const FVector Mid = Body->GetActorLocation();
        for (int32 Side = 0; Side < 2; ++Side)
        {
            M.Palm[Side] = FVector(Mid.X, Mid.Y, Feet.Z + V.MeetHandZ) + M.Normal * V.MeetBodyDeep + Right * ((Side == 0 ? -1.f : 1.f) * V.MeetBodyOut);
            M.PalmN[Side] = M.Normal;
            M.bPalm[Side] = true;
            M.PalmLocal[Side] = Body->GetActorTransform().InverseTransformPosition(M.Palm[Side]);
        }
        return;
    }
    M.bLow = false;
    if (PalmGait::Blocked())
    {
        for (int32 Side = 0; Side < 2; ++Side)
            for (int32 I = 0; I < 3 && !M.bPalm[Side]; ++I)
            {
                const FVector Over = Feet + FVector(0., 0., GaitLowTo) + Right * double(Side == 0 ? -GaitLowOut : GaitLowOut) + Fwd * double(Distance + R + 2.f + 10.f * I);
                FHitResult H;
                if (!World->SweepSingleByChannel(H, Over, Over - FVector(0., 0., GaitLowTo - GaitLowFrom), FQuat::Identity, Channel, FCollisionShape::MakeSphere(GaitLowBall), Params, Response)) continue;
                if (H.bStartPenetrating) break;        // it is higher than that
                if (H.ImpactNormal.Z < .5) continue;
                M.Palm[Side] = H.ImpactPoint; M.PalmN[Side] = FVector::UpVector; M.bPalm[Side] = true;
            }
        M.bLow = M.bPalm[0] && M.bPalm[1] && FMath::Abs(M.Palm[0].Z - M.Palm[1].Z) < 20.;
        if (M.bLow)
        {
            for (int32 Side = 0; Side < 2 && M.Thing.IsValid(); ++Side) M.PalmLocal[Side] = M.Thing->GetActorTransform().InverseTransformPosition(M.Palm[Side]);
            return;
        }
        M.bPalm[0] = M.bPalm[1] = false;
    }
    for (int32 Side = 0; Side < 2; ++Side)
    {
        const FVector Off = Right * ((Side == 0 ? -1.f : 1.f) * V.MeetHandOut);
        for (int32 Row = 0; Row < 3 && !M.bPalm[Side]; ++Row)
        {
            if (Row == 1)
            {
                const FVector Over = Feet + FVector(0., 0., V.MeetHandZ + 10.f) + Off + Fwd * (Distance + R + 18.f);
                FHitResult H;
                if (World->LineTraceSingleByChannel(H, Over, Over - FVector(0., 0., 65.), Channel, Params, Response) && H.bBlockingHit && !H.bStartPenetrating && H.ImpactNormal.Z > .5)
                {
                    M.Palm[Side] = H.ImpactPoint; M.PalmN[Side] = FVector::UpVector; M.bPalm[Side] = true;
                    break;
                }
            }
            const FVector From = Feet + FVector(0., 0., V.MeetHandZ - 20.f * Row) + Off;
            FHitResult H;
            if (!World->LineTraceSingleByChannel(H, From, From + Fwd * Far, Channel, Params, Response) || !H.bBlockingHit) continue;
            FVector P = H.ImpactPoint, N = H.ImpactNormal;
            if (FVector::DotProduct(N, M.Normal) < .3f) N = M.Normal;
            M.Palm[Side] = P; M.PalmN[Side] = N; M.bPalm[Side] = true;
        }
        if (M.bPalm[Side] && M.Thing.IsValid()) M.PalmLocal[Side] = M.Thing->GetActorTransform().InverseTransformPosition(M.Palm[Side]);
    }
}

void Run2Game2EndPivot(FRun2Game2State& M)
{
    if (!M.bPivot) return;
    if (AGulfCharacter* Hero = M.Hero.Get())
        if (UCharacterMovementComponent* Move = Hero->GetCharacterMovement())
            if (FMath::IsNearlyEqual(Move->MaxWalkSpeed, M.PivotMine, .01f)) Move->MaxWalkSpeed = M.PivotTheirs;
    M.bPivot = false;
}

void Run2Game2Tick(AGulfCharacter& Hero, UCharacterMovementComponent& Move, int32 B, float Speed, float Was, float Rate, bool bGround, float Dt)
{
    FRun2Game2State& M = GRun2Game2S;
    const FRun2GameValues& V = GRun2GameV;
    if (M.Hero.Get() != &Hero)
    {
        Run2Game2EndPivot(M);
        M = FRun2Game2State();
        M.Hero = &Hero;
    }
    const bool bKeys = !Move.GetCurrentAcceleration().IsNearlyZero();
    const bool bCan = bGround && !Hero.IsDead() && !Hero.IsAiming() && !Hero.bIsCrouched && !Hero.IsBoardWalking() && !Hero.IsSwimmingNow();
    const bool bGait = (B & 32) && (B & 2048) && V.MeetLean >= 1.5f && PalmGait::Blocked();
    const float MeetFrom = bGait ? FMath::Min(V.MeetFrom, GaitMeetFrom) : V.MeetFrom;

    const FVector Here = Hero.GetActorLocation();
    FVector Step = M.bHadPlace ? Here - M.Place : FVector::ZeroVector;
    const double RawStep = Step.Size2D();
    const double Put = (B & 1024) ? FMath::Max(250., double(FMath::Max3(Was, Speed, Move.GetMaxSpeed())) * double(Dt) * V.ReachShare + V.ReachMargin) : 250.;
    if (Step.SizeSquared() > Put * Put) { Step = FVector::ZeroVector; M.Had = 0.f; }
    float Went = M.bHadPlace && Dt > 1.e-4f ? float(Step.Size2D()) / Dt : 0.f;
    M.Place = Here; M.bHadPlace = true;
    const float HadBefore = FMath::Max(M.Had - V.MeetForget * Dt, 0.f);
    M.Had = FMath::Max(Went, M.Had - V.MeetForget * Dt);

    bool bWill = true;
    if (B & 4096)
    {
        const double Now = Hero.GetWorld() ? Hero.GetWorld()->GetTimeSeconds() : 0.;
        const bool bSkipped = M.TickAt >= 0. && Now - M.TickAt > FMath::Max(.12, 2.5 * double(Dt));
        const float Own = FMath::Max3(Was, Speed, Move.GetMaxSpeed()) * V.WillShare;
        const float Raw = float(RawStep);
        const bool bPlaced = bSkipped || M.TickAt < 0. || Hero.IsDead() || Hero.IsBoardWalking() || Hero.GetAttachParentActor() != nullptr || Move.MovementMode == MOVE_None ||
                             Raw > Own * FMath::Max(Dt, M.LastDt) + V.WillSlack;
        M.TickAt = Now; M.LastDt = Dt;
        if (bPlaced)
        {
            if (!M.bPlaced && (M.Had > MeetFrom || M.MeetT >= 0.f || M.Arms > 0.f))
                UE_LOG(LogTemp, Display, TEXT("PALM_RUN2GAME3 WILL the game placed or carried him (step %.0f cm in %.0f ms, own reach %.0f cm%s%s%s): the speed he had (%.0f) and his way are forgotten%s"), Raw, Dt * 1000.f,
                    Own * FMath::Max(Dt, M.LastDt) + V.WillSlack, bSkipped ? TEXT(", ticks were left out") : TEXT(""), Hero.IsBoardWalking() ? TEXT(", the walk to a door") : TEXT(""), Hero.IsDead() ? TEXT(", dead") : TEXT(""),
                    M.Had, M.MeetT >= 0.f || M.Arms > 0.f ? TEXT(", the meeting is dropped at once") : TEXT(""));
            Step = FVector::ZeroVector; Went = 0.f;
            M.Had = 0.f; M.WasWent = 0.f; M.Dir = FVector::ZeroVector; M.WillAgo = 10.f; M.WillFrames = 100;
            M.MeetT = -1.f; M.Arms = 0.f; M.Out = 0.f; M.Rel = 0.f; M.PushE = 0.f; M.Stand = 0.f; M.bStood = false; M.bLeaving = false; M.SeenAgo = 10.f; M.bPalm[0] = M.bPalm[1] = false;
            M.bStill = M.bAtThing = false; M.StillT = 0.f; M.StillFrames = 0; M.Hold = 0.f; M.Thing = nullptr; M.Kind = 0; M.Keep = M.Stay = M.PushT = 0.f;
        }
        else
        {
            const FVector Ask = Move.GetCurrentAcceleration().GetSafeNormal2D(), Way = FVector(Step.X, Step.Y, 0.).GetSafeNormal();
            if (bGround && bKeys && Went > MeetFrom && FVector::DotProduct(Ask, Way) > V.WillAlong) { M.WillAgo = 0.f; M.WillFrames = 0; }
            else { M.WillAgo = FMath::Min(M.WillAgo + Dt, 10.f); M.WillFrames = FMath::Min(M.WillFrames + 1, 100); }
            M.Had = FMath::Min(M.Had, FMath::Max(Own, HadBefore));
        }
        M.bPlaced = bPlaced;
        bWill = !bPlaced && (M.WillFrames <= 2 || M.WillAgo <= V.MeetWill);
    }
    else { M.TickAt = -1.; M.bPlaced = false; M.WillAgo = 10.f; M.WillFrames = 100; }
    const float Had = M.Had;
    const float WasWent = M.WasWent;
    M.WasWent = Went;

    {
        const bool bDrop = GRun2GameS.bAim;
        if (!Hero.IsAiming() || !(B & 512)) M.AimGrace = 0.f;
        else if (M.bWasDrop && !bDrop) M.AimGrace = .3f;
        else M.AimGrace = FMath::Max(M.AimGrace - Dt, 0.f);
        M.bWasDrop = bDrop;
    }

    if (!(B & 32))
    {
        M.Arms = 0.f; M.MeetT = -1.f; M.Out = 0.f; M.Rel = 0.f; M.PushE = 0.f; M.Hold = 0.f; M.Stand = 0.f; M.bStood = false; M.bLeaving = false; M.bPalm[0] = M.bPalm[1] = false;
    }
    else if (M.MeetT < 0.f)
    {
        M.SeenAgo += Dt;
        if (Went > 30.f && Went > .6f * Had) M.Dir = FVector(Step.X, Step.Y, 0.).GetSafeNormal();
        bool bSees = false, bTouch = false;
        if (bCan && bWill && Had > MeetFrom && !M.Dir.IsNearlyZero())
        {
            FHitResult Hit;
            if (Run2Game2Sweep(Hero, M.Dir, FMath::Max(Went, .5f * Had) * V.MeetLook + V.MeetNear, V.MeetLift, Hit))
            {
                const FVector N = FVector(Hit.Normal.X, Hit.Normal.Y, 0.).GetSafeNormal();
                if (!N.IsNearlyZero() && FVector::DotProduct(N, M.Dir) < -V.MeetHead && (!bGait || ((Had > V.MeetFrom || Run2Game2Tall(Hero, M.Dir, Hit, Had)) && Run2Game2Soon(M, V, Hit, Had))))
                {
                    AActor* Thing = Hit.GetActor();
                    const bool bNew = M.SeenAgo > .25f || M.Thing.Get() != Thing;
                    bSees = true;
                    bTouch = Hit.Distance <= V.MeetTouch;
                    M.Normal = N; M.Thing = Thing; M.Kind = Cast<ACharacter>(Thing) ? 2 : 1; M.SeenAgo = 0.f;
                    if (bNew && bGait && M.Kind == 2) M.WalkerSide = FVector::DotProduct(Thing->GetActorLocation() - Here, Hero.GetActorRightVector()) >= 0. ? 1.f : -1.f;
                    if (bNew || !(M.bPalm[0] || M.bPalm[1])) Run2Game2Palms(Hero, M, V, Hit.Distance);
                    if (bNew)
                        UE_LOG(LogTemp, Display, TEXT("PALM_RUN2GAME2 he sees %s %.0f cm ahead at %.0f cm/s (%s): the hands come up; palms %d %d"), Thing ? *Thing->GetName() : TEXT("a thing"), Hit.Distance, Speed,
                            M.Kind == 2 ? TEXT("a walker") : TEXT("a wall or a car"), M.bPalm[0] ? 1 : 0, M.bPalm[1] ? 1 : 0);
                }
            }
        }
        M.Arms = FMath::FInterpConstantTo(M.Arms, bSees ? 1.f : 0.f, Dt, 1.f / (bSees ? V.MeetIn : V.MeetDrop));

        const bool bSeen = M.SeenAgo < .25f;
        const bool bHard = Dt > 1.e-4f && (WasWent - Went) / Dt > V.WallLoss && bKeys && Went < Had * V.MeetShare;
        // Who does not sprint meets a thing only once it has really stopped him: along a wall he brushes it, and up a stair he sees a riser before every step.
        const bool bSlow = Had <= V.MeetFrom;
        if (bCan && bWill && Had > MeetFrom && (bSlow ? bSeen && bKeys && Went < .5f * Had : bTouch || (!bSeen && bHard)) && !M.Dir.IsNearlyZero())
        {
            if (!bSeen)
            {
                M.Normal = -M.Dir; M.Thing = nullptr; M.Kind = 1;
                Run2Game2Palms(Hero, M, V, 0.f);
            }
            M.MeetT = 0.f; M.Out = 0.f; M.Rel = 0.f; M.PushE = 0.f; M.bLeaving = false; M.Stand = 0.f; M.bStood = false;
            if (M.Kind == 2 && M.Thing.IsValid()) M.WalkerSide = FVector::DotProduct(M.Thing->GetActorLocation() - Here, Hero.GetActorRightVector()) >= 0. ? 1.f : -1.f;

            M.bDead = M.Kind == 1 && bSeen && FVector::DotProduct(M.Normal, M.Dir) < -V.MeetDead;
            M.Met = Had;
            M.Goes = bGait && M.Kind == 2 && Went > GaitGoes * Had ? 1.f : 0.f;
            M.Scale = bSlow ? FMath::GetMappedRangeValueClamped(FVector2f(155.f, 690.f), FVector2f(.2f, 1.f), Had) : 1.f;
            ++M.Serial;
            UE_LOG(LogTemp, Display, TEXT("PALM_RUN2GAME2 he meets %s: %.0f > %.0f cm/s in %.0f ms, the capsule went %.0f cm/s (he had %.0f; %s%s; arms %.2f; palms %d %d; weapon slot %d)"),
                M.Kind == 2 ? TEXT("a walker") : TEXT("a wall or a car"), Was, Speed, Dt * 1000.f, Went, Had, bSeen ? TEXT("seen ahead") : TEXT("not seen ahead"), M.bDead ? TEXT(", head on") : TEXT(""), M.Arms,
                M.bPalm[0] ? 1 : 0, M.bPalm[1] ? 1 : 0, Hero.GetEquippedSlot());
        }
    }
    else
    {

        bool bPush = false;
        if (V.MeetLean > 0.f && !((B & 2048) && V.MeetLean >= 1.5f) && M.bStood && !M.bLeaving && bCan && bKeys && Went < V.MeetStand && !M.Dir.IsNearlyZero())
        {
            FHitResult Hit;
            if (Run2Game2Sweep(Hero, M.Dir, V.MeetTouch + V.MeetNear, V.MeetLift, Hit))
            {
                const FVector N = FVector(Hit.Normal.X, Hit.Normal.Y, 0.).GetSafeNormal();
                bPush = Hit.Distance <= V.MeetTouch && !N.IsNearlyZero() && FVector::DotProduct(N, Move.GetCurrentAcceleration().GetSafeNormal2D()) < -.5;
            }
        }

        if (!(bPush && M.MeetT >= V.MeetSettle)) M.MeetT += Dt;
        const bool bGoes = bGait && M.Kind == 2 && !M.bStood && Went > GaitGoes * M.Met;
        M.Goes = FMath::FInterpConstantTo(M.Goes, bGoes ? 1.f : 0.f, Dt, 8.f);
        const float Holds = bGoes ? GaitGoesHold : V.MeetHold, Ends = bGoes ? GaitGoesEnd : V.MeetEnd;
        M.PushE = FMath::FInterpConstantTo(M.PushE, bPush ? 1.f : 0.f, Dt, 5.f);
        if (bPush) M.Rel = FMath::Max(M.Rel - Dt / .15f, 0.f);
        else if (M.MeetT >= Holds) M.Rel = FMath::Min(M.Rel + Dt / FMath::Max(Ends - Holds, .01f), 1.f);

        if (Went < V.MeetStand) { M.bStood = true; M.bDead = false; }
        M.Stand = FMath::FInterpConstantTo(M.Stand, (Went < V.MeetStand || M.bDead) && !M.bLeaving ? 1.f : 0.f, Dt, 1.f / V.MeetBodyIn);
        if (M.bDead && M.MeetT > .12f) M.bDead = false;
        if (!M.bLeaving && (!bCan || (M.bStood && M.MeetT > .10f && Went > (bGait ? FMath::Min(V.MeetLeave, .55f * M.Met) : V.MeetLeave))))
        {
            M.bLeaving = true;
            UE_LOG(LogTemp, Display, TEXT("PALM_RUN2GAME2 the meeting is let go after %.2f s at %.0f cm/s (the keys took him away)"), M.MeetT, Went);
        }
        if (M.bLeaving) M.Out = FMath::Min(M.Out + Dt / V.MeetLeaveOut, 1.f);
        if (M.Rel >= 1.f || M.Out >= 1.f)
        {
            M.MeetT = -1.f; M.Arms = 0.f; M.Out = 0.f; M.Rel = 0.f; M.PushE = 0.f; M.Stand = 0.f; M.bStood = false; M.bLeaving = false; M.SeenAgo = 10.f;
            if (M.Keep <= 0.f) M.bPalm[0] = M.bPalm[1] = false;
        }
    }

    {
        const bool bRule = (B & 2048) && (B & 32) && V.MeetLean >= 1.5f;
        bool bAt = false;
        const UPalmMotionAnimInstance* const Anim = bGait && Hero.GetMesh() ? Cast<UPalmMotionAnimInstance>(Hero.GetMesh()->GetAnimInstance()) : nullptr;
        const bool bPushes = bGait && Anim && !Anim->bRootLock;         // he pushes: with his feet, not with his fists
        if (bRule && bCan && bKeys && Went < (M.bStill ? 1.5f : 1.f) * V.MeetIdleStill && (M.bStill || bPushes || (M.MeetT >= 0.f && M.bStood && !M.bLeaving)))
        {
            const FVector Ask = Move.GetCurrentAcceleration().GetSafeNormal2D();
            FHitResult Hit;
            if (!Ask.IsNearlyZero() && FVector::DotProduct(Ask, Hero.GetActorForwardVector()) > V.MeetIdleFace && Run2Game2Sweep(Hero, Ask, V.MeetTouch + V.MeetNear, V.MeetLift, Hit))
            {
                const FVector N = FVector(Hit.Normal.X, Hit.Normal.Y, 0.).GetSafeNormal();
                bAt = Hit.Distance <= V.MeetTouch + (M.bStill ? 4.f : 0.f) && !N.IsNearlyZero() && FVector::DotProduct(N, Ask) < -.5;
                if (bAt && bPushes && !M.bStill && M.MeetT < 0.f)
                {
                    M.Normal = N; M.Thing = Hit.GetActor(); M.Kind = Cast<APawn>(Hit.GetActor()) && Cast<ACharacter>(Hit.GetActor()) ? 2 : 1;
                    if (M.Kind == 1) Run2Game2Palms(Hero, M, V, Hit.Distance);
                }
            }
            // Something holds him that no line finds.
            M.PushT = bPushes && Went < 25.f && Anim->LeadRole.IsNone() && FVector::DotProduct(Ask, Hero.GetActorForwardVector()) > V.MeetIdleFace ? M.PushT + Dt : 0.f;
            if (M.PushT > GaitPushes)
            {
                if (!bAt && !M.bStill && M.MeetT < 0.f)
                {
                    M.Normal = -Ask; M.Thing = nullptr; M.Kind = 1;
                    Run2Game2Palms(Hero, M, V, 0.f);
                }
                bAt = true;
            }
        }
        else M.PushT = 0.f;
        if (bAt && !M.bStill) M.bFresh = bPushes && FMath::Max(Had, Speed) < 60.f;
        M.StillT = bAt && M.bStill ? M.StillT + Dt : 0.f;
        M.StillFrames = bAt && M.bStill ? M.StillFrames + 1 : 0;
        const bool bNoKeys = bAt && ((M.StillT >= (bGait ? .06f : V.MeetIdleKeys) && M.StillFrames >= 2) || (bGait && M.bFresh));
        if (bAt != M.bStill)
            UE_LOG(LogTemp, Display, TEXT("PALM_RUN2GAME3 %s (the capsule went %.0f cm/s, the movement says %.0f, the meeting %.2f s, he stood there %.2f s)"), bAt ? TEXT("he stands at the thing with the keys held into it: the driver gets the capsule's real speed") :
                TEXT("the way is free or the keys are let go: the speed and the keys go back to the driver"), Went, Speed, M.MeetT, M.AtThingT);
        if (bNoKeys && !M.bAtThing)
            UE_LOG(LogTemp, Display, TEXT("PALM_RUN2GAME3 he has stood at the thing %.2f s: the driver gets no keys now (the idle; free again they come back as a fresh press)"), M.StillT);
        M.AtThingT = bAt ? M.AtThingT + Dt : 0.f;
        M.bStill = bAt;
        M.bAtThing = bNoKeys;

        // A hand to the wall for as long as he pushes, and the shoes where they are until he walks off.
        const int32 Slot = Hero.GetEquippedSlot();
        if (bGait && bAt && M.Keep <= 0.f && !M.Normal.IsNearlyZero())
        {
            const double Aside = FVector::DotProduct(M.Normal, Hero.GetActorRightVector());
            M.KeepSide = Slot == 1 || (Slot <= 0 && Aside > .3) ? 0 : 1;
            if (Slot <= 0 && !M.bPalm[M.KeepSide] && M.bPalm[1 - M.KeepSide]) M.KeepSide = 1 - M.KeepSide;
        }
        const bool bKeeps = bGait && bAt && M.Kind == 1 && Slot <= 1 && M.bPalm[M.KeepSide];
        M.Keep = bGait ? FMath::FInterpConstantTo(M.Keep, bKeeps ? 1.f : 0.f, Dt, bKeeps ? 1.f / .22f : 1.f / .26f) : 0.f;
        if (M.Keep <= 0.f && M.MeetT < 0.f && M.Arms <= 0.f && bGait) M.bPalm[0] = M.bPalm[1] = false;

        const float Yaw = float(Hero.GetActorRotation().Yaw);
        const bool bMeets = M.MeetT >= 0.f && M.bStood && !M.bLeaving;
        if (bMeets) M.StayYaw = Yaw;
        const bool bStays = bGait && bCan && (bMeets || M.Stay > 0.f) && Went < (bMeets ? V.MeetStand : 14.f) && (bAt || bMeets || !bKeys) && FMath::Abs(FMath::FindDeltaAngleDegrees(M.StayYaw, Yaw)) < 10.f;
        M.Stay = !bGait ? 0.f : bStays ? 1.f : FMath::Max(M.Stay - Dt / .13f, 0.f);
    }
    if ((B & 32) && M.Thing.IsValid() && Cast<APawn>(M.Thing.Get()))
        for (int32 Side = 0; Side < 2; ++Side)
            if (M.bPalm[Side]) M.Palm[Side] = M.Thing->GetActorTransform().TransformPosition(M.PalmLocal[Side]);

    {
        float Wanted = 0.f;
        const ACharacter* Body = (B & 32) && M.Kind == 2 ? Cast<ACharacter>(M.Thing.Get()) : nullptr;
        if (Body && bGround && Body->GetCapsuleComponent() && Hero.GetCapsuleComponent())
        {
            const FVector To = Body->GetActorLocation() - Hero.GetActorLocation();
            const float Gap = float(To.Size2D()) - Body->GetCapsuleComponent()->GetScaledCapsuleRadius() - Hero.GetCapsuleComponent()->GetScaledCapsuleRadius();
            if (Gap < V.HoldNear && FVector::DotProduct(To.GetSafeNormal2D(), Hero.GetActorForwardVector()) > .6) Wanted = 1.f;
        }
        M.Hold = FMath::FInterpConstantTo(M.Hold, Wanted, Dt, Wanted > 0.f ? 6.f : 4.f);
    }

    float TurnWanted = 0.f;
    if ((B & (128 | 256)) && bGround && M.bServed && Speed > V.TurnSpeed && !Hero.bUseControllerRotationYaw)
        TurnWanted = FMath::Clamp((FMath::Abs(Rate) - V.TurnFrom) / (V.TurnFull - V.TurnFrom), 0.f, 1.f);
    M.Turn = (B & (128 | 256)) ? FMath::FInterpTo(M.Turn, TurnWanted, Dt, TurnWanted > M.Turn ? V.TurnIn : V.TurnOut) : 0.f;
    if (TurnWanted > 0.f) M.TurnSide = Rate > 0.f ? 1.f : -1.f;
    if (TurnWanted == 0.f && M.Turn < .01f) M.Turn = 0.f;

    const float View = float(Hero.GetControlRotation().Yaw);
    const float ViewRate = M.bHadView && Dt > 1.e-4f ? FMath::FindDeltaAngleDegrees(M.LastView, View) / Dt : 0.f;
    M.LastView = View; M.bHadView = true;
    M.Swing = M.Swing * FMath::Exp(-Dt / .25f) + ViewRate * Dt;
    M.ServedAgo = M.bServed ? 0.f : FMath::Min(M.ServedAgo + Dt, 10.f);
    if (M.bPivot)
    {
        M.PivotT += Dt;
        const bool bMine = FMath::IsNearlyEqual(Move.MaxWalkSpeed, M.PivotMine, .01f);
        const FVector Ask = Move.GetCurrentAcceleration().GetSafeNormal2D();
        const float Off = Ask.IsNearlyZero() ? 0.f : FMath::Abs(FMath::FindDeltaAngleDegrees(float(Hero.GetActorRotation().Yaw), (B & 16384) ? View : float(Ask.Rotation().Yaw)));
        if (!(B & 256) || !bMine || !bCan || !bKeys || M.PivotT > V.PivotMost || (M.PivotT > .15f && Off < 30.f))
        {
            UE_LOG(LogTemp, Display, TEXT("PALM_RUN2GAME2 the pivot ends after %.2f s at %.0f cm/s (he faces %.0f deg off his keys): the limit goes back to %.0f"), M.PivotT, Speed, Off, M.PivotTheirs);
            if (bMine) Move.MaxWalkSpeed = M.PivotTheirs;
            M.bPivot = false;
        }
        else
        {
            M.PivotMine = FMath::Max(FMath::Min(M.PivotMine, Speed + 1.f) - V.PivotRate * Dt, V.PivotSpeed);
            Move.MaxWalkSpeed = M.PivotMine;
        }
    }
    else if ((B & 256) && bCan && bKeys && (M.bServed || ((B & 16384) && M.ServedAgo < .3f)) && Speed > V.PivotFrom && Move.MaxWalkSpeed > V.PivotFrom)
    {
        const FVector Ask = Move.GetCurrentAcceleration().GetSafeNormal2D(), Way = Hero.GetVelocity().GetSafeNormal2D();
        const float Off = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(float(FVector::DotProduct(Ask, Way)), -1.f, 1.f)));

        const float Off2 = FMath::Abs(FMath::FindDeltaAngleDegrees(float(Hero.GetActorRotation().Yaw), View));
        const bool bBegin = (B & 16384) ? (Off2 > V.PivotAngle && FMath::Abs(M.Swing) > V.PivotSwing && FVector::DotProduct(Ask, Hero.GetActorForwardVector()) > .3)
                                        : (Off > V.PivotAngle && Off < V.PivotMostAngle && FMath::Abs(ViewRate) > V.PivotView);
        if (Run2Game3Why() >= 3 && FMath::Abs(M.Swing) > 10.f)
            UE_LOG(LogTemp, Display, TEXT("PALM_RUN2GAME3 PIVOT RULE frame %.0f ms: keys off his way %.0f deg, the view off his facing %.0f deg, view rate %.0f deg/s, swing %.0f deg, speed %.0f, served %d: %s"), Dt * 1000.f, Off, Off2, ViewRate, M.Swing,
                Speed, M.bServed ? 1 : 0, bBegin ? TEXT("BEGINS") : TEXT("no"));
        if (bBegin)
        {
            M.bPivot = true; M.PivotT = 0.f; M.PivotTheirs = Move.MaxWalkSpeed; M.PivotMine = Speed;
            Move.MaxWalkSpeed = M.PivotMine;
            UE_LOG(LogTemp, Display, TEXT("PALM_RUN2GAME2 the pivot: his keys ask %.0f deg off his way at %.0f cm/s: the limit dips to %.0f at %.0f cm/s2"), Off, Speed, V.PivotSpeed, V.PivotRate);
        }
    }
}
}

int32 PalmRun2Game::Bits()
{
    Run2GameStart();
    return PalmRun2B::On() ? GPalmRun2Game : 0;
}

int32 PalmRun2Game::Gait(const ACharacter& Character, int32 Today, bool bSprintLoop, const FVector& LocalVelocity, float DeltaSeconds)
{
    const int32 B = Bits();
    if (!B || !Character.IsPlayerControlled()) return Today;
    FRun2GameState& S = GRun2GameS;
    const FRun2GameValues& V = GRun2GameV;
    int32 Out = Today;
    bool bKept = false, bLetGo = false;
    float Angle = 0.f;
    if ((B & 1) && Today == 0 && bSprintLoop)
    {

        Angle = FMath::Abs(FMath::RadiansToDegrees(FMath::Atan2(LocalVelocity.Y, LocalVelocity.X)));
        if (Angle <= V.BendAngle) S.Outside = 0.f;
        else S.Outside += DeltaSeconds;
        if (Angle <= V.BendAngle || (Angle <= V.BendMost && S.Outside <= V.BendGrace)) { Out = 2; bKept = true; }
        else bLetGo = true;
    }
    else S.Outside = 0.f;

    bool bLegs = false;
    if ((B & 4) && Out != 0)
        if (const AGulfCharacter* Hero = Cast<AGulfCharacter>(&Character))
            if (Hero->IsAiming())
            {
                if ((B & 16) && S.bAim && Out == 2) bLegs = true;
                else { Out = 0; bKept = false; }
            }
    GRun2GameLegs.store(bLegs);
    if (bKept)
    {
        if (!S.bKept) { S.KeptFrames = 0; S.KeptMost = 0.f; }
        ++S.KeptFrames;
        S.KeptMost = FMath::Max(S.KeptMost, Angle);
    }
    else if (S.bKept)
        UE_LOG(LogTemp, Display, TEXT("PALM_RUN2GAME the model kept the sprint for %d frames while his way bent (at most %.0f deg off his facing)%s"), S.KeptFrames, S.KeptMost,
            bLetGo ? TEXT(" and now lets it go") : TEXT(""));
    if (bLetGo && !S.bLetGo)
        UE_LOG(LogTemp, Display, TEXT("PALM_RUN2GAME the model lets the sprint go: his way is %.0f deg off his facing for %.2f s (the driver's own loop is shown)"), Angle, S.Outside);
    S.bKept = bKept;
    S.bLetGo = bLetGo;
    S.bServed = Out == 2;
    return Out;
}

void PalmRun2Game::SpeedSet(AGulfCharacter& Hero)
{
    if (!Hero.IsPlayerControlled()) return;
    FRun2GameState& S = GRun2GameS;
    UCharacterMovementComponent* Move = Hero.GetCharacterMovement();
    if (!Move) return;
    if (!(Bits() & 4) || !Hero.IsAiming() || !Move->IsMovingOnGround() || Hero.IsBoardWalking() || Hero.IsDead() || (S.Hero.IsValid() && S.Hero.Get() != &Hero))
    {
        S.bAim = false;
        return;
    }
    const FRun2GameValues& V = GRun2GameV;
    const float Speed = float(Hero.GetVelocity().Size2D());
    const float Theirs = Move->MaxWalkSpeed;
    if (!S.bAim)
    {
        if (Speed <= V.DropFrom || Speed <= Theirs + 60.f) return;
        S.Hero = &Hero;
        S.bAim = true;
        S.AimMine = Speed;
        S.AimSeconds = 0.f;
        UE_LOG(LogTemp, Display, TEXT("PALM_RUN2GAME the aim at %.0f cm/s: the limit comes down to %.0f at %.0f cm/s2"), Speed, Theirs, V.DropRate);
    }
    S.AimTheirs = Theirs;
    Move->MaxWalkSpeed = S.AimMine;
}

void PalmRun2Game::CrouchAsked(AGulfCharacter& Hero)
{
    if (!(Bits() & 4) || !Hero.IsPlayerControlled()) return;
    FRun2GameState& S = GRun2GameS;
    UCharacterMovementComponent* Move = Hero.GetCharacterMovement();
    if (!Move || S.bCrouch || Hero.bIsCrouched || !Move->IsMovingOnGround() || (S.Hero.IsValid() && S.Hero.Get() != &Hero)) return;
    const float Speed = float(Hero.GetVelocity().Size2D());
    if (Speed <= GRun2GameV.DropFrom || Speed <= Move->MaxWalkSpeedCrouched + 60.f) return;
    S.Hero = &Hero;
    S.bCrouch = true;
    S.CrouchTheirs = Move->MaxWalkSpeedCrouched;
    S.CrouchMine = Speed;
    S.CrouchSeconds = 0.f;
    Move->MaxWalkSpeedCrouched = S.CrouchMine;
    UE_LOG(LogTemp, Display, TEXT("PALM_RUN2GAME the crouch at %.0f cm/s: the limit comes down to %.0f at %.0f cm/s2"), Speed, S.CrouchTheirs, GRun2GameV.DropRate);
}

void PalmRun2Game::Tick(AGulfCharacter& Hero, float DeltaSeconds)
{
    if (!Hero.IsPlayerControlled()) return;
    FRun2GameState& S = GRun2GameS;
    UCharacterMovementComponent* Move = Hero.GetCharacterMovement();
    if (!Move) return;
    if (S.Hero.Get() != &Hero)
    {
        Run2GameEndCrouch(S);
        S = FRun2GameState();
        S.Hero = &Hero;
        GRun2GameBank.store(0.f); GRun2GameRock.store(0.f); GRun2GameWall.store(false);
    }
    const int32 B = Bits();
    const FRun2GameValues& V = GRun2GameV;
    const float Speed = float(Hero.GetVelocity().Size2D());
    const bool bGround = Move->IsMovingOnGround();

    const float Yaw = float(Hero.GetActorRotation().Yaw);
    const float Rate = S.bHadYaw && DeltaSeconds > 1.e-4f ? FMath::FindDeltaAngleDegrees(S.LastYaw, Yaw) / DeltaSeconds : 0.f;
    S.LastYaw = Yaw;
    S.bHadYaw = true;
    float Wanted = 0.f;
    if ((B & 2) && bGround && S.bServed && Speed > V.BankFrom && !Hero.bUseControllerRotationYaw)
        Wanted = FMath::Clamp(Rate * V.BankPerRate * FMath::Min(Speed / 690.f, 1.f), -V.BankMost, V.BankMost);
    if ((B & 2) && (B & (128 | 256)) && Wanted != 0.f && GRun2Game2S.Turn > 0.f)
    {
        const float Most = FMath::Lerp(V.BankMost, FMath::Max(V.TurnBank, V.BankMost), GRun2Game2S.Turn);
        Wanted = FMath::Clamp(Rate * V.BankPerRate * (1.f + V.TurnBankMore * GRun2Game2S.Turn) * FMath::Min(Speed / 690.f, 1.f), -Most, Most);
    }
    S.Bank = (B & 2) ? FMath::FInterpTo(S.Bank, Wanted, DeltaSeconds, FMath::Abs(Wanted) > FMath::Abs(S.Bank) ? V.BankIn : V.BankOut) : 0.f;
    if (Wanted == 0.f && FMath::Abs(S.Bank) < .02f) S.Bank = 0.f;
    GRun2GameBank.store(S.Bank);

    if (S.bAim)
    {
        const bool bMine = FMath::IsNearlyEqual(Move->MaxWalkSpeed, S.AimMine, .01f);
        if (!(B & 4) || !Hero.IsAiming() || !bGround || !bMine)
        {
            if (bMine) Move->MaxWalkSpeed = S.AimTheirs;
            S.bAim = false;
        }
        else
        {
            S.AimSeconds += DeltaSeconds;
            S.AimMine = FMath::Max(FMath::Min(S.AimMine, Speed + 1.f) - V.DropRate * DeltaSeconds, S.AimTheirs);
            if (S.AimMine <= S.AimTheirs + .5f || S.AimSeconds > V.DropMost)
            {
                Move->MaxWalkSpeed = S.AimTheirs;
                S.bAim = false;
                UE_LOG(LogTemp, Display, TEXT("PALM_RUN2GAME the aim's limit is down after %.2f s at %.0f cm/s"), S.AimSeconds, Speed);
            }
            else Move->MaxWalkSpeed = S.AimMine;
        }
    }
    if (S.bCrouch)
    {
        S.CrouchSeconds += DeltaSeconds;
        const bool bOver = !(B & 4) || !bGround || (S.CrouchSeconds > .15f && !Hero.bIsCrouched) || S.CrouchSeconds > V.DropMost ||
                           !FMath::IsNearlyEqual(Move->MaxWalkSpeedCrouched, S.CrouchMine, .01f);
        const float Next = FMath::Max(FMath::Min(S.CrouchMine, Speed + 1.f) - V.DropRate * DeltaSeconds, S.CrouchTheirs);
        if (bOver || Next <= S.CrouchTheirs + .5f)
        {
            Run2GameEndCrouch(S);
            UE_LOG(LogTemp, Display, TEXT("PALM_RUN2GAME the crouch's limit is down after %.2f s at %.0f cm/s"), S.CrouchSeconds, Speed);
        }
        else
        {
            S.CrouchMine = Next;
            Move->MaxWalkSpeedCrouched = S.CrouchMine;
        }
    }

    const float Before = FMath::Max(S.Peak - V.WallForget * DeltaSeconds, 0.f);
    S.Peak = FMath::Max(Speed, Before);
    if ((B & 8) && !(B & 32) && S.WallLeft <= 0.f && Before > V.WallFrom && Speed < Before * V.WallShare && DeltaSeconds > 1.e-4f &&
        (S.Was - Speed) / DeltaSeconds > V.WallLoss && bGround && !Hero.IsDead() && !Hero.IsAiming() && !Hero.bIsCrouched &&
        Move->GetMaxSpeed() > V.WallFrom && !Move->GetCurrentAcceleration().IsNearlyZero())
    {
        S.WallTotal = S.WallLeft = V.WallIn + V.WallHold + V.WallBack;
        GRun2GameWall.store(true);
        UE_LOG(LogTemp, Display, TEXT("PALM_RUN2GAME a wall: %.0f > %.0f cm/s in %.0f ms (he had %.0f): the pose goes out over %.2f s, the trunk rocks %.0f deg"),
            S.Was, Speed, DeltaSeconds * 1000.f, Before, V.WallOut, V.WallRock);
    }
    if (S.WallLeft > 0.f)
    {
        const float T = S.WallTotal - S.WallLeft;
        float E = 1.f;
        if (T < V.WallIn) E = FMath::SmoothStep(0.f, 1.f, T / V.WallIn);
        else if (T > V.WallIn + V.WallHold) E = 1.f - FMath::SmoothStep(0.f, 1.f, (T - V.WallIn - V.WallHold) / V.WallBack);
        S.WallLeft -= DeltaSeconds;
        if (!(B & 8) || S.WallLeft <= 0.f) { S.WallLeft = 0.f; E = 0.f; }
        GRun2GameRock.store(E);
        GRun2GameWall.store(S.WallLeft > 0.f && T < FMath::Max(V.WallOut, .16f) + .1f);
    }
    Run2Game2Tick(Hero, *Move, B, Speed, S.Was, Rate, bGround, DeltaSeconds);
    S.Was = Speed;
}

double PalmRun2Game::Bank()
{
    return double(GRun2GameBank.load());
}

double PalmRun2Game::BankShift() { return double(GRun2GameV.BankShift); }
double PalmRun2Game::BankHead() { return double(GRun2GameV.BankHead); }

bool PalmRun2Game::LegsOnly(bool bWanted)
{
    static bool bLatched = false;
    if (GRun2GameLegs.load()) bLatched = true;
    else if (bWanted) bLatched = false;
    return bLatched;
}

double PalmRun2Game::WallStride(float DeltaSeconds)
{
    return GRun2GameWall.load() ? double(GRun2GameV.WallSteps) * .5 * DeltaSeconds : 0.;
}

float PalmRun2Game::Out(float Today)
{
    return GRun2GameWall.load() ? GRun2GameV.WallOut : Today;
}

void PalmRun2Game::Rock(FPoseContext& Output)
{
    const float E = GRun2GameRock.load();
    if (E <= 0.f) return;
    const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
    static const FName Names[6] = { TEXT("spine_01"), TEXT("neck_01"), TEXT("foot_l"), TEXT("ball_l"), TEXT("foot_r"), TEXT("ball_r") };
    int32 At[6];
    for (int32 I = 0; I < 6; ++I)
    {
        const int32 Index = Bones.GetPoseBoneIndexForBoneName(Names[I]);
        const FCompactPoseBoneIndex Compact = Index != INDEX_NONE ? Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Index)) : FCompactPoseBoneIndex(INDEX_NONE);
        if (!Compact.IsValid()) return;
        At[I] = Compact.GetInt();
    }
    FCSPose<FCompactPose> Shown;
    Shown.InitPose(Output.Pose);
    const auto Where = [&Shown, &At](int32 I) { return Shown.GetComponentSpaceTransform(FCompactPoseBoneIndex(At[I])).GetLocation(); };
    const FVector Forward = FVector::VectorPlaneProject((Where(3) - Where(2)) + (Where(5) - Where(4)), FVector::UpVector).GetSafeNormal();
    if (Forward.IsNearlyZero()) return;
    const FVector Axis = FVector::CrossProduct(FVector::UpVector, -Forward).GetSafeNormal();
    const auto Turn = [&](int32 I, float Degrees)
    {
        const FCompactPoseBoneIndex Bone(At[I]);
        const FCompactPoseBoneIndex Parent = Bones.GetParentBoneIndex(Bone);
        const FQuat Above = Parent.IsValid() ? Shown.GetComponentSpaceTransform(Parent).GetRotation() : FQuat::Identity;
        const FQuat Q(Axis, FMath::DegreesToRadians(Degrees));
        Output.Pose[Bone].SetRotation((Above.Inverse() * Q * Above * Output.Pose[Bone].GetRotation()).GetNormalized());
    };
    Turn(0, GRun2GameV.WallRock * E);
    Turn(1, -GRun2GameV.WallRock * GRun2GameV.WallHead * E);
}

FPalmRun2GameIn PalmRun2Game::In(const ACharacter* Owner)
{
    FPalmRun2GameIn Out;
    const int32 B = Bits();
    const FRun2Game2State& M = GRun2Game2S;
    if (!(B & (32 | 64 | 128 | 256)) || !Owner || M.Hero.Get() != Owner) return Out;
    const FRun2GameValues& V = GRun2GameV;
    if (B & 32)
    {
        Out.MeetArms = M.Arms; Out.MeetT = M.MeetT; Out.MeetOut = M.Out; Out.MeetKind = M.Kind; Out.MeetSerial = M.Serial; Out.MeetStand = M.Stand;
        Out.MeetRel = M.Rel; Out.MeetLeanIn = V.MeetLeanIn * M.PushE;
        const int32 Slot = M.Hero.IsValid() ? M.Hero->GetEquippedSlot() : 0;
        Out.Armed = Slot <= 0 ? 0 : Slot == 1 ? 1 : 2;
        for (int32 Side = 0; Side < 2; ++Side) { Out.bMeetPalm[Side] = M.bPalm[Side]; Out.MeetPalm[Side] = M.Palm[Side]; Out.MeetPalmN[Side] = M.PalmN[Side]; }
        Out.MeetHold = V.MeetHold; Out.MeetEnd = V.MeetEnd; Out.MeetBodyIn = V.MeetBodyIn; Out.MeetChest = V.MeetChest; Out.MeetDip = V.MeetDip; Out.MeetNod = V.MeetNod;
        Out.MeetStep = V.MeetStep; Out.MeetStagger = V.MeetStagger;
        Out.MeetRock = M.Kind == 2 ? V.MeetRockBody : V.MeetRock;
        Out.MeetBack = M.Kind == 2 ? V.MeetBackBody : V.MeetBack;
        Out.Hold = M.Hold; Out.HoldRock = V.HoldRock;
        if ((B & 8192) && M.Kind == 2)
        {
            Out.bWalker = true; Out.bMeetPalm[0] = Out.bMeetPalm[1] = false;
            Out.MeetRock = V.WalkerRock; Out.MeetBack = V.WalkerBack; Out.HoldRock = V.WalkerHoldRock; Out.HoldBack = V.HoldBack;
            Out.WalkerLean = -M.WalkerSide * V.WalkerLean; Out.WalkerAside = -M.WalkerSide * V.WalkerAside;
        }
        Out.MeetKeep = M.Keep; Out.MeetKeepSide = M.KeepSide; Out.MeetStay = M.Stay;
        Out.bHipGives = PalmGait::Blocked();
        Out.MeetKeepLow = M.bLow && Slot <= 0 ? 1.f : 0.f;
        if (Out.bWalker && PalmGait::Blocked())
        {
            Out.WalkerArm = 1.f; Out.MeetOther = 0.f; Out.MeetKeepSide = Slot == 1 || M.WalkerSide < 0.f ? 0 : 1;
            const float Rest = 1.f - GaitGoesEases * M.Goes;        // his trunk hardly gives when nobody stops him
            Out.MeetChest *= Rest; Out.MeetRock *= Rest; Out.MeetBack *= Rest; Out.MeetDip *= Rest; Out.MeetNod *= Rest;
        }
        if (const float S = M.Scale; S < 1.f)
        {
            Out.MeetChest *= S; Out.MeetRock *= S; Out.MeetDip *= S; Out.MeetBack *= S; Out.MeetNod *= S; Out.WalkerLean *= S; Out.WalkerAside *= S;
            Out.MeetBodyIn = FMath::Lerp(.17f, Out.MeetBodyIn, S); Out.MeetStep = FMath::Lerp(.25f, Out.MeetStep, S); Out.MeetStagger = FMath::Lerp(18.f, Out.MeetStagger, S); Out.MeetAhead = .5f * S * S;
            if (M.Met < GaitOneHand) Out.MeetOther = 0.f;
        }
    }
    if (B & 64)
    {
        Out.LandT = M.LandT; Out.LandIn = V.LandIn; Out.LandDown = V.LandDown; Out.LandUp = V.LandUp; Out.LandDip = V.LandDip; Out.LandLean = V.LandLean; Out.LandArms = V.LandArms;
    }
    if (B & (128 | 256))
    {
        Out.Turn = M.Turn; Out.TurnArms = V.TurnArms; Out.TurnDrop = V.TurnDrop * (M.bPivot ? 1.6f : 1.f); Out.TurnTrack = V.TurnTrack; Out.TurnTip = V.TurnTip;
        if ((B & 16384) && M.Turn > 0.f)
        {
            Out.TurnPlant = M.TurnSide;
            Out.PlantFrom = V.PlantFrom; Out.PlantIn = V.PlantIn; Out.PlantMost = V.PlantMost; Out.PlantReach = V.PlantReach; Out.PlantDrop = V.PlantDrop; Out.PlantHurry = V.PlantHurry; Out.PlantOuter = V.PlantOuter;
            Out.PlantAhead = V.PlantAhead; Out.PlantLean = V.PlantLean; Out.PlantUnder = V.PlantUnder;
        }
    }
    return Out;
}

int32 PalmRun2Game::Gait2(const ACharacter& Character, int32 Told, bool bLoopOnFeet, float DeltaSeconds)
{
    if (!Character.IsPlayerControlled()) return Told;
    const int32 B = Bits();
    FRun2Game2State& M = GRun2Game2S;
    const UCharacterMovementComponent* Move = Character.GetCharacterMovement();
    const AGulfCharacter* Hero = Cast<AGulfCharacter>(&Character);
    if (!(B & (64 | 128 | 256)) || !Move || !Hero)
    {
        M.bServed = Told == 2; M.LandT = -1.f; M.bWasFalling = false; M.TurnKept = 0.f;
        return Told;
    }
    const FRun2GameValues& V = GRun2GameV;
    const float Speed = float(Character.GetVelocity().Size2D());
    const bool bFalling = Move->IsFalling(), bGround = Move->IsMovingOnGround();
    const bool bAsks = !Move->GetCurrentAcceleration().IsNearlyZero() && Move->GetMaxSpeed() > V.LandFrom && !Hero->IsAiming() && !Character.bIsCrouched && !Hero->IsDead();
    int32 Out = Told;

    if ((B & 64) && M.bWasFalling && !bFalling && bGround && Speed > V.LandFrom && bAsks)
    {
        M.LandT = 0.f;
        UE_LOG(LogTemp, Display, TEXT("PALM_RUN2GAME2 he lands running at %.0f cm/s: the model takes the landing (the landing clip is not shown)"), Speed);
    }
    else if (M.LandT >= 0.f)
    {
        M.LandT += DeltaSeconds;
        if (!(B & 64) || !bGround || !bAsks || Speed < .6f * V.LandFrom || M.LandT > V.LandDown + V.LandUp + .1f) M.LandT = -1.f;
    }
    M.bWasFalling = bFalling;
    if (M.LandT >= 0.f && M.LandT <= V.LandKeep) Out = 2;

    if ((B & (128 | 256)) && Out != 2 && bLoopOnFeet && bGround && bAsks && M.Turn > .25f && M.TurnKept < V.TurnGrace)
    {
        if (M.TurnKept <= 0.f) UE_LOG(LogTemp, Display, TEXT("PALM_RUN2GAME2 the hard turn keeps the sprint at %.0f cm/s (regime %.2f)"), Speed, M.Turn);
        Out = 2;
        M.TurnKept += DeltaSeconds;
    }
    else if (M.Turn <= .05f) M.TurnKept = 0.f;
    M.bServed = Out == 2;
    return Out;
}

float PalmRun2Game::Shown(const ACharacter& Character, float Speed)
{
    if (!(Bits() & 512) || !Character.IsPlayerControlled()) return Speed;
    const FRun2GameState& S = GRun2GameS;
    return (S.bAim || GRun2Game2S.AimGrace > 0.f) && S.Hero.Get() == &Character ? FMath::Min(Speed, S.AimTheirs) : Speed;
}

int32 PalmRun2Game::AtThing(const ACharacter& Character)
{
    const FRun2Game2State& M = GRun2Game2S;
    if (!M.bStill || M.Hero.Get() != &Character || !(Bits() & 2048) || !Character.IsPlayerControlled()) return 0;
    const UCharacterMovementComponent* Move = Character.GetCharacterMovement();
    const AGulfCharacter* Hero = M.Hero.Get();
    if (!(Move && Hero && Move->IsMovingOnGround() && !Move->GetCurrentAcceleration().IsNearlyZero() && !Hero->IsAiming() && !Character.bIsCrouched && !Hero->IsDead() && !Hero->IsBoardWalking())) return 0;
    return M.bAtThing ? 2 : 1;
}

bool PalmRun2Game::Held(const ACharacter& Character)
{
    const FRun2Game2State& M = GRun2Game2S;
    return M.Hold > .5f && M.Kind == 2 && M.Hero.Get() == &Character && (Bits() & 8192) && (Bits() & 32) && Character.IsPlayerControlled();
}

namespace
{
int32 GPalmRun2GameWhy = 0;
FAutoConsoleVariableRef CVarPalmRun2GameWhy(TEXT("palm.Run2Game.Why"), GPalmRun2GameWhy,
    TEXT("RUN2 sprint 2 in the game: 1 = a log line whenever the motion service takes the player's character for displaced (which rule, the step, the frame, the reach); 2 = also every step over 150 cm that was not; 3 = also what the pivot's rule reads while the view swings. No number changes."));
double GRun2Game3Speed = 0.;
int32 Run2Game3Why() { return GPalmRun2GameWhy; }
}

double PalmRun2Game::Reach(const AActor* Owner, double Fixed, double Seconds)
{
    const ACharacter* Character = Cast<ACharacter>(Owner);
    if (!Character || !Character->IsPlayerControlled()) return Fixed;
    const UCharacterMovementComponent* Move = Character->GetCharacterMovement();
    const double Now = Character->GetVelocity().Size2D();
    const double Limit = FMath::Max3(Move ? double(Move->GetMaxSpeed()) : 0., Now, GRun2Game3Speed);
    GRun2Game3Speed = Now;
    if (!(Bits() & 1024)) return Fixed;
    return FMath::Max(Fixed, Limit * FMath::Clamp(Seconds, 0., 1.) * double(GRun2GameV.ReachShare) + double(GRun2GameV.ReachMargin));
}

void PalmRun2Game::Why(const AActor* Owner, bool bGap, double Elapsed, float Dt, double Step, double Reach)
{
    if (GPalmRun2GameWhy <= 0 || !(bGap || (GPalmRun2GameWhy >= 2 && Step > 150.))) return;
    const ACharacter* Character = Cast<ACharacter>(Owner);
    if (!Character || !(Character->IsPlayerControlled() || Character == GRun2GameS.Hero.Get())) return;
    const bool bTime = Elapsed > FMath::Max(.12, 2.5 * double(Dt)), bFar = Step > Reach;
    UE_LOG(LogTemp, Display, TEXT("PALM_RUN2GAME3 %s rule=%s step=%.1f cm reach=%.1f cm (build 39: 250.0) since the last service %.3f s, frame %.3f s, he goes %.0f cm/s, limit %.0f, bits %d"),
        bGap ? TEXT("DISPLACED") : TEXT("a long step, NOT displaced"), bTime && bFar ? TEXT("time+distance") : bTime ? TEXT("time") : bFar ? TEXT("distance") : TEXT("none"), Step, Reach, Elapsed, Dt,
        Character->GetVelocity().Size2D(), Character->GetCharacterMovement() ? Character->GetCharacterMovement()->GetMaxSpeed() : 0.f, Bits());
}
