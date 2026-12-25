#include "PalmRun2SeamB.h"
#include "PalmRun2B.h"
#include "PalmGait.h"
#include "PalmMotion.h"
#include "PalmWeaponCarry.h"
#include "GulfCharacter.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include <atomic>

namespace
{
int32 GPalmRun2SeamB = 0;
FAutoConsoleVariableRef CVarPalmRun2SeamB(TEXT("palm.Run2SeamB"), GPalmRun2SeamB,
    TEXT("RUN2 sprint 2, the seams: bits 1 order in the node, 2 acceleration (lean, knees, arms grow with the speed), 4 braking look, ")
    TEXT("8 braking run before a stop (short), 16 with 8: long, 32 the rise after a start. 0 = off. Start: [PalmRun2SeamB] Run2SeamB=, -PalmRun2SeamB=."));

struct FSeamBValues
{

    float PostureFrom = 250.f, PostureTo = 560.f;
    float PostureEntry = 330.f;
    float PostureGrow = .80f, PostureFall = .50f;
    float SoftLean = 10.5f, SoftDriveThigh = 46.f, SoftFoldKnee = 82.f, SoftReachThigh = 30.f, SoftHeelStrike = 0.f, SoftHeelFloat = 0.f;
    float ArmFrom = 280.f, ArmTo = 640.f;
    float ArmGrow = 1.10f, ArmFall = .50f;
    float ArmArmed = .30f;
    float SoftArmSwing = 24.f, SoftElbowPump = 8.f, SoftElbow = 72.f, SoftArmBack = 12.f, SoftArmFlare = 4.f, SoftArmAcross = 20.f, SoftArmOut = 16.f;

    float BrakeLeast = 150.f, BrakeFull = 1000.f;
    float BrakeIn = .30f, BrakeOut = .35f;
    float BrakeLookFrom = 250.f;
    float BrakeLean = 14.f, BrakeAhead = .60f, BrakeHeel = 16.f, BrakeHipDrop = 4.f, BrakeDriveThigh = 40.f, BrakeArmSwing = .65f, BrakeArmOut = 10.f, BrakeDuty = .07f;

    float BrakeFrom = 450.f;
    float BrakeTo = 0.f;
    float BrakeShort = 1000.f, BrakeLong = 500.f;
    float Over = 40.f, Under = 40.f;

    float RateLeast = .55f, RateMost = 1.8f;
    float CadenceSlow = 174.f, CadenceSlowSpeed = 367.f, CadenceFast = 216.f, CadenceFastSpeed = 690.f;
    float MostSeconds = 2.5f;
    float LookAfter = .30f;

    float Rise = 520.f;
};
FSeamBValues GSeamB;
bool GSeamBRead = false;

void SeamBRead()
{
    GSeamBRead = true;
    GSeamB = FSeamBValues();
    FConfigFile Ini;
    Ini.Read(FPaths::ProjectConfigDir() / TEXT("DefaultPalmRun2SeamB.ini"));
    const TCHAR* S = TEXT("PalmRun2SeamB");
#define SEAMB(N) Ini.GetFloat(S, TEXT(#N), GSeamB.N)
    SEAMB(PostureFrom); SEAMB(PostureTo); SEAMB(PostureEntry); SEAMB(PostureGrow); SEAMB(PostureFall); SEAMB(SoftLean); SEAMB(SoftDriveThigh); SEAMB(SoftFoldKnee); SEAMB(SoftReachThigh); SEAMB(SoftHeelStrike); SEAMB(SoftHeelFloat);
    SEAMB(ArmFrom); SEAMB(ArmTo); SEAMB(ArmGrow); SEAMB(ArmFall); SEAMB(ArmArmed);
    SEAMB(SoftArmSwing); SEAMB(SoftElbowPump); SEAMB(SoftElbow); SEAMB(SoftArmBack); SEAMB(SoftArmFlare); SEAMB(SoftArmAcross); SEAMB(SoftArmOut);
    SEAMB(BrakeLeast); SEAMB(BrakeFull); SEAMB(BrakeIn); SEAMB(BrakeOut); SEAMB(BrakeLookFrom);
    SEAMB(BrakeLean); SEAMB(BrakeAhead); SEAMB(BrakeHeel); SEAMB(BrakeHipDrop); SEAMB(BrakeDriveThigh); SEAMB(BrakeArmSwing); SEAMB(BrakeArmOut); SEAMB(BrakeDuty);
    SEAMB(BrakeFrom); SEAMB(BrakeTo); SEAMB(BrakeShort); SEAMB(BrakeLong); SEAMB(Over); SEAMB(Under); SEAMB(RateLeast); SEAMB(RateMost); SEAMB(CadenceSlow); SEAMB(CadenceSlowSpeed); SEAMB(CadenceFast); SEAMB(CadenceFastSpeed); SEAMB(MostSeconds); SEAMB(LookAfter); SEAMB(Rise);
#undef SEAMB
    GSeamB.PostureTo = FMath::Max(GSeamB.PostureTo, GSeamB.PostureFrom + 10.f);
    GSeamB.ArmTo = FMath::Max(GSeamB.ArmTo, GSeamB.ArmFrom + 10.f);
    GSeamB.PostureGrow = FMath::Max(GSeamB.PostureGrow, .02f);
    GSeamB.PostureFall = FMath::Max(GSeamB.PostureFall, .02f);
    GSeamB.RateLeast = FMath::Clamp(GSeamB.RateLeast, .2f, 1.f);
    GSeamB.RateMost = FMath::Clamp(GSeamB.RateMost, 1.f, 4.f);
    GSeamB.CadenceFastSpeed = FMath::Max(GSeamB.CadenceFastSpeed, GSeamB.CadenceSlowSpeed + 10.f);
    GSeamB.ArmGrow = FMath::Max(GSeamB.ArmGrow, .02f);
    GSeamB.ArmFall = FMath::Max(GSeamB.ArmFall, .02f);
    GSeamB.BrakeFull = FMath::Max(GSeamB.BrakeFull, GSeamB.BrakeLeast + 10.f);
    GSeamB.BrakeIn = FMath::Max(GSeamB.BrakeIn, .01f);
    GSeamB.BrakeOut = FMath::Max(GSeamB.BrakeOut, .01f);
    GSeamB.BrakeShort = FMath::Max(GSeamB.BrakeShort, 50.f);
    GSeamB.BrakeLong = FMath::Max(GSeamB.BrakeLong, 50.f);
    GSeamB.Rise = FMath::Max(GSeamB.Rise, 50.f);
}

void SeamBStart()
{
    if (GSeamBRead) return;
    SeamBRead();
    FConfigFile Ini;
    Ini.Read(FPaths::ProjectConfigDir() / TEXT("DefaultPalmRun2SeamB.ini"));
    const TCHAR* From = TEXT("code");
    int32 Value = 0, Wanted = 0;
    if (Ini.GetInt(TEXT("PalmRun2SeamB"), TEXT("Run2SeamB"), Wanted)) { Value = Wanted; From = TEXT("config"); }
    if (FParse::Value(FCommandLine::Get(), TEXT("-PalmRun2SeamB="), Wanted)) { Value = Wanted; From = TEXT("command-line"); }
    GPalmRun2SeamB = Value;
    UE_LOG(LogTemp, Display, TEXT("PALM_RUN2SEAMB start value=%d from=%s brake_from=%.0f brake_to=%.0f short=%.0f long=%.0f over=%.0f rise=%.0f arm_grow=%.2f posture_grow=%.2f"),
        Value, From, GSeamB.BrakeFrom, GSeamB.BrakeTo, GSeamB.BrakeShort, GSeamB.BrakeLong, GSeamB.Over, GSeamB.Rise, GSeamB.ArmGrow, GSeamB.PostureGrow);
}

FAutoConsoleCommand CmdPalmRun2SeamBReload(TEXT("palm.Run2SeamB.Reload"), TEXT("RUN2 sprint 2, the seams: read the numbers of Config/DefaultPalmRun2SeamB.ini again."),
    FConsoleCommandDelegate::CreateLambda([] { SeamBRead(); }));

std::atomic<float> GSeamBPhase{0.f};
std::atomic<bool> GSeamBArmed{false};
std::atomic<bool> GSeamBStop{false};

struct FSeamBPose
{
    float Arm = 1.f, Posture = 1.f, Brake = 0.f, LastSpeed = 0.f, Drive = 0.f, Longer = 0.f;
    bool bHad = false;
};
// palm.Gait.Weight: out of a start or a turn he drives himself off. How hard he gains speed (cm/s2) says whether, how fast he is already says how much of it is left.
constexpr float DriveLeast = 180.f, DriveFull = 420.f, DriveIn = .05f, DriveOut = .45f, DriveSlow = 480.f, DriveFast = 860.f;
constexpr float DriveLean = 23.f, DriveHipDrop = 3.f, DriveAhead = .27f, DriveKneeUp = 72.f, DriveReach = 42.f, DriveFold = 64.f, DriveStride = .18f;
constexpr float DriveArmSwing = 58.f, DriveElbowPump = 27.f, DriveElbow = 88.f, DriveArmed = .3f;
FSeamBPose GSeamBPose;

struct FSeamBRun
{
    TWeakObjectPtr<const AGulfCharacter> Hero;
    bool bWasForward = false;
    bool bBraking = false, bWrote = false, bEnding = false;
    const TCHAR* Why = TEXT("");
    FVector Dir = FVector::ZeroVector;
    float Mine = 0.f, Theirs = 0.f, Seconds = 0.f, LastPhase = 0.f, Rate = 0.f;
    float LookLeft = 0.f;

    bool bCapWrote = false;
    float Cap = 0.f, CapMine = 0.f, CapTheirs = 0.f;
};
FSeamBRun GSeamBRun;

// palm.Gait.Stop: the run brakes harder, and down to where the clip of the stop begins now. The running model stays on down to 280 cm/s.
constexpr float SeamBHarder = 1.4f, SeamBStopTo = 330.f;
float SeamBTo(float Sprint) { return GSeamB.BrakeTo > 0.f ? GSeamB.BrakeTo : PalmGait::Stop() ? FMath::Min(Sprint, SeamBStopTo) : Sprint; }

bool SeamBUsable(const AGulfCharacter& Hero)
{
    const UCharacterMovementComponent* Move = Hero.GetCharacterMovement();
    return Move && Hero.IsPlayerControlled() && !Hero.IsDead() && Move->IsMovingOnGround() && !Hero.bIsCrouched && !Hero.IsAiming() &&
           !Hero.IsBoardWalking() && !Hero.bUseControllerRotationYaw && (Hero.GetEquippedSlot() == 0 || FPalmWeaponCarry::IsLow(Hero));
}

void SeamBEnd(AGulfCharacter& Hero, const TCHAR* Why, bool bHandedBack = false)
{
    FSeamBRun& R = GSeamBRun;
    if (!R.bBraking) return;
    UCharacterMovementComponent* Move = Hero.GetCharacterMovement();
    if (R.bWrote && Move && FMath::IsNearlyEqual(Move->MaxWalkSpeed, R.Mine, .01f)) Move->MaxWalkSpeed = R.Theirs;
    UE_LOG(LogTemp, Display, TEXT("PALM_RUN2SEAMB braking run ends (%s) after %.2f s at %.0f cm/s, limit %.0f, phase %.3f"), Why, R.Seconds,
        Hero.GetVelocity().Size2D(), R.Mine, GSeamBPhase.load());
    R.bBraking = R.bWrote = R.bEnding = false;
    R.Seconds = 0.f;
    R.LookLeft = bHandedBack ? GSeamB.LookAfter : 0.f;
    if (!bHandedBack) GSeamBStop.store(false);
}
}

int32 PalmRun2SeamB::Bits()
{
    SeamBStart();
    return PalmRun2B::On() ? GPalmRun2SeamB : 0;
}

bool PalmRun2SeamB::Early()
{
    return PalmRun2B::Early() || (Bits() & 1) != 0;
}

void PalmRun2SeamB::Shape(TFunctionRef<float*(const TCHAR*)> Key, float Speed, float DeltaSeconds, bool bComesIn, double Phase)
{
    const int32 B = Bits();
    FSeamBPose& P = GSeamBPose;
    GSeamBPhase.store(float(Phase));
    if (!(B & 6))
    {
        P = FSeamBPose();
        return;
    }
    const FSeamBValues& V = GSeamB;
    const float Gained = P.bHad && DeltaSeconds > 1.e-4f ? (Speed - P.LastSpeed) / DeltaSeconds : 0.f, Lost = FMath::Max(0.f, -Gained);
    P.LastSpeed = Speed;
    const auto Soften = [&Key](const TCHAR* Name, float Soft, float Share)
    {
        if (Share >= 1.f) return;
        if (float* Value = Key(Name)) *Value = FMath::Lerp(Soft, *Value, FMath::Max(Share, 0.f));
    };
    if (B & 2)
    {

        const float U = FMath::Clamp((Speed - V.PostureFrom) / (V.PostureTo - V.PostureFrom), 0.f, 1.f);
        if (bComesIn || !P.bHad) P.Posture = Speed >= V.PostureEntry ? 1.f : U;
        else if (U > P.Posture) P.Posture = FMath::FInterpConstantTo(P.Posture, U, DeltaSeconds, 1.f / V.PostureGrow);
        else if (Lost > 30.f) P.Posture = FMath::FInterpConstantTo(P.Posture, U, DeltaSeconds, 1.f / V.PostureFall);
        const float Posture = P.Posture >= 1.f ? 1.f : P.Posture * P.Posture * (3.f - 2.f * P.Posture);
        Soften(TEXT("Lean"), V.SoftLean, Posture);
        Soften(TEXT("DriveThigh"), V.SoftDriveThigh, Posture);
        Soften(TEXT("FoldKnee"), V.SoftFoldKnee, Posture);
        Soften(TEXT("ReachThigh"), V.SoftReachThigh, Posture);
        Soften(TEXT("HeelStrike"), V.SoftHeelStrike, Posture);
        Soften(TEXT("HeelFloat"), V.SoftHeelFloat, Posture);

        float Wanted = FMath::Clamp((Speed - V.ArmFrom) / (V.ArmTo - V.ArmFrom), 0.f, 1.f);
        if (GSeamBArmed.load()) Wanted = FMath::Min(Wanted, V.ArmArmed);
        const bool bArmed = GSeamBArmed.load();
        if (bComesIn || !P.bHad) P.Arm = Wanted;
        else if (Wanted > P.Arm) P.Arm = FMath::FInterpConstantTo(P.Arm, Wanted, DeltaSeconds, 1.f / V.ArmGrow);
        else if (Lost > 30.f || bArmed) P.Arm = FMath::FInterpConstantTo(P.Arm, Wanted, DeltaSeconds, 1.f / V.ArmFall);
        const float Arm = P.Arm >= 1.f ? 1.f : P.Arm * P.Arm * (3.f - 2.f * P.Arm);
        Soften(TEXT("ArmSwing"), V.SoftArmSwing, Arm);
        Soften(TEXT("ElbowPump"), V.SoftElbowPump, Arm);
        Soften(TEXT("Elbow"), V.SoftElbow, Arm);
        Soften(TEXT("ArmBack"), V.SoftArmBack, Arm);
        Soften(TEXT("ArmFlare"), V.SoftArmFlare, Arm);
        Soften(TEXT("ArmAcross"), V.SoftArmAcross, Arm);
        Soften(TEXT("ArmOut"), V.SoftArmOut, Arm);
    }
    else P.Arm = P.Posture = 1.f;
    if (B & 4)
    {
        const float Wanted = bComesIn || Speed < V.BrakeLookFrom ? 0.f : GSeamBStop.load() ? 1.f : FMath::Clamp((Lost - V.BrakeLeast) / (V.BrakeFull - V.BrakeLeast), 0.f, 1.f);
        if (bComesIn || !P.bHad) P.Brake = 0.f;
        else P.Brake = FMath::FInterpConstantTo(P.Brake, Wanted, DeltaSeconds, 1.f / (Wanted > P.Brake ? V.BrakeIn : V.BrakeOut));
        if (P.Brake > 0.f)
        {
            const float K = P.Brake * P.Brake * (3.f - 2.f * P.Brake);
            if (float* Value = Key(TEXT("Lean"))) *Value -= V.BrakeLean * K;
            if (float* Value = Key(TEXT("AheadShare"))) *Value = FMath::Lerp(*Value, V.BrakeAhead, K);
            if (float* Value = Key(TEXT("HeelStrike"))) *Value = FMath::Lerp(*Value, V.BrakeHeel, K);
            if (float* Value = Key(TEXT("HeelFloat"))) *Value = FMath::Lerp(*Value, 0.f, K);
            if (float* Value = Key(TEXT("HipDrop"))) *Value += V.BrakeHipDrop * K;
            if (float* Value = Key(TEXT("DriveThigh"))) *Value = FMath::Lerp(*Value, FMath::Min(*Value, V.BrakeDriveThigh), K);
            if (float* Value = Key(TEXT("ArmSwing"))) *Value *= FMath::Lerp(1.f, V.BrakeArmSwing, K);
            if (float* Value = Key(TEXT("ArmOut"))) *Value += V.BrakeArmOut * K;
            if (float* Value = Key(TEXT("Duty"))) *Value = FMath::Min(*Value + V.BrakeDuty * K, .55f);
        }
    }
    else P.Brake = 0.f;
    const float Drives = PalmGait::Weight() && !bComesIn ? PalmGait::SetsOff() * FMath::SmoothStep(DriveLeast, DriveFull, Gained) : 0.f;
    P.Drive = bComesIn || !P.bHad ? 0.f : FMath::FInterpConstantTo(P.Drive, Drives, DeltaSeconds, 1.f / (Drives > P.Drive ? DriveIn : DriveOut));
    const float Pushes = P.Drive * (1.f - FMath::SmoothStep(DriveSlow, DriveFast, Speed)) * (1.f - P.Brake);
    P.Longer = DriveStride * Pushes;
    if (Pushes > 0.f)
    {
        const auto Rather = [&Key](const TCHAR* Name, float To, float Share) { if (float* Value = Key(Name)) *Value = FMath::Lerp(*Value, To, Share); };
        const float Arms = Pushes * (GSeamBArmed.load() ? DriveArmed : 1.f);
        Rather(TEXT("Lean"), DriveLean, Pushes);
        Rather(TEXT("AheadShare"), DriveAhead, Pushes);
        Rather(TEXT("DriveThigh"), DriveKneeUp, Pushes);
        Rather(TEXT("ReachThigh"), DriveReach, Pushes);
        Rather(TEXT("FoldKnee"), DriveFold, Pushes);
        Rather(TEXT("ArmSwing"), DriveArmSwing, Arms);
        Rather(TEXT("ElbowPump"), DriveElbowPump, Arms);
        Rather(TEXT("Elbow"), DriveElbow, Arms);
        if (float* Value = Key(TEXT("HipDrop"))) *Value += DriveHipDrop * Pushes;
    }
    P.bHad = true;
}

double PalmRun2SeamB::Longer()
{
    return 1. + double(GSeamBPose.Longer);
}

void PalmRun2SeamB::Keys(AGulfCharacter& Hero, float Forward, float Turn)
{
    FSeamBRun& R = GSeamBRun;
    const int32 B = Bits();
    const bool bMine = R.Hero.Get() == &Hero;
    if (!Hero.IsPlayerControlled()) return;
    GSeamBArmed.store(B != 0 && Hero.GetEquippedSlot() != 0 && FPalmWeaponCarry::IsLow(Hero));
    if (!(B & 8))
    {
        if (bMine && R.bBraking) SeamBEnd(Hero, TEXT("switched off"));
        R.bWasForward = false;
        R.Hero = &Hero;
        return;
    }
    const bool bKey = FMath::Abs(Forward) > .01f || FMath::Abs(Turn) > .01f;
    if (bKey && R.LookLeft > 0.f) { R.LookLeft = 0.f; GSeamBStop.store(false); }
    if (bMine && R.bBraking)
    {
        if (bKey) SeamBEnd(Hero, TEXT("a key"));
        else if (!SeamBUsable(Hero)) SeamBEnd(Hero, TEXT("not on his feet"));
        else if (R.bEnding) SeamBEnd(Hero, R.Why, true);
        else Hero.AddMovementInput(R.Dir, 1.f);
    }
    else if (R.bWasForward && bMine && !bKey && SeamBUsable(Hero))
    {
        const FVector Velocity = Hero.GetVelocity();
        const float Speed = float(Velocity.Size2D());
        const FVector Along = Velocity.GetSafeNormal2D();
        if (Speed > GSeamB.BrakeFrom && FVector::DotProduct(Along, Hero.GetActorForwardVector().GetSafeNormal2D()) > .9)
        {
            R.bBraking = true;
            GSeamBStop.store(true);
            R.bWrote = false;
            R.Dir = Along;
            R.Mine = Speed;
            R.Seconds = 0.f;
            R.LastPhase = GSeamBPhase.load();
            R.bEnding = false;

            const FSeamBValues& V = GSeamB;
            const float Nominal = ((B & 16) ? V.BrakeLong : V.BrakeShort) * (PalmGait::Stop() ? SeamBHarder : 1.f);
            const float To = SeamBTo(UPalmMotionLibrary::ActivePlan().SprintSpeed);
            const auto Cadence = [&V](float At) { return FMath::Lerp(V.CadenceSlow, V.CadenceFast, FMath::Clamp((At - V.CadenceSlowSpeed) / (V.CadenceFastSpeed - V.CadenceSlowSpeed), 0.f, 1.f)) / 60.f; };
            const float Steps = .5f * (Cadence(Speed) + Cadence(To)) * FMath::Max(Speed - To, 1.f);
            const float Wanted = Steps / Nominal;
            const float Next = 1.f - FMath::Frac(2.f * R.LastPhase);
            float Count = Next;
            for (int32 K = 0; K < 8; ++K)
                if (const float Try = Next + K; Try >= .45f && (Count < .45f || FMath::Abs(Try - Wanted) < FMath::Abs(Count - Wanted))) Count = Try;
            R.Rate = FMath::Clamp(Steps / FMath::Max(Count, .45f), V.RateLeast * Nominal, V.RateMost * Nominal);
            Hero.AddMovementInput(R.Dir, 1.f);

            if (UCharacterMovementComponent* Move = Hero.GetCharacterMovement())
            {
                R.Theirs = Move->MaxWalkSpeed;
                Move->MaxWalkSpeed = R.Mine;
                R.bWrote = true;
            }
            UE_LOG(LogTemp, Display, TEXT("PALM_RUN2SEAMB braking run begins at %.0f cm/s (%s, %.0f cm/s2: %.0f for %.2f steps), phase %.3f"), Speed,
                (B & 16) ? TEXT("long") : TEXT("short"), Nominal, R.Rate, Count, R.LastPhase);
        }
    }
    R.Hero = &Hero;
    R.bWasForward = bKey;
}

void PalmRun2SeamB::Limit(AGulfCharacter& Hero, float DeltaSeconds)
{
    FSeamBRun& R = GSeamBRun;
    const int32 B = Bits();
    UCharacterMovementComponent* Move = Hero.GetCharacterMovement();
    if (!Move || R.Hero.Get() != &Hero) return;
    const FSeamBValues& V = GSeamB;
    const float Speed = float(Hero.GetVelocity().Size2D());
    const float Sprint = UPalmMotionLibrary::ActivePlan().SprintSpeed;
    if (!R.bBraking && R.LookLeft > 0.f)
    {
        R.LookLeft -= DeltaSeconds;
        if (R.LookLeft <= 0.f) GSeamBStop.store(false);
    }
    if (R.bBraking)
    {
        if (!(B & 8)) { SeamBEnd(Hero, TEXT("switched off")); return; }
        if (!SeamBUsable(Hero)) { SeamBEnd(Hero, TEXT("not on his feet")); return; }
        if (!R.bWrote || !FMath::IsNearlyEqual(Move->MaxWalkSpeed, R.Mine, .01f)) R.Theirs = Move->MaxWalkSpeed;
        const float To = SeamBTo(Sprint);
        R.Seconds += DeltaSeconds;
        if (R.bEnding) { Move->MaxWalkSpeed = R.Mine; R.bWrote = true; return; }
        R.Mine = FMath::Max(FMath::Min(R.Mine, Speed + 1.f) - R.Rate * DeltaSeconds, To - V.Under);

        const float Phase = GSeamBPhase.load();
        const bool bLanding = FMath::FloorToInt(2.f * Phase) != FMath::FloorToInt(2.f * R.LastPhase) || Phase < R.LastPhase;
        R.LastPhase = Phase;
        if (R.Mine <= To + V.Over && bLanding) { R.bEnding = true; R.Why = TEXT("a landing"); }
        else if (R.Mine <= To - V.Under + .5f) { R.bEnding = true; R.Why = TEXT("the floor of the limit"); }
        else if (R.Seconds > V.MostSeconds || Speed < To - V.Under - 40.f) { SeamBEnd(Hero, TEXT("too long or too slow")); return; }
        Move->MaxWalkSpeed = R.Mine;
        R.bWrote = true;
        return;
    }

    if (!(B & 32) || !SeamBUsable(Hero))
    {
        if (R.bCapWrote && FMath::IsNearlyEqual(Move->MaxWalkSpeed, R.CapMine, .01f)) Move->MaxWalkSpeed = R.CapTheirs;
        R.bCapWrote = false;
        R.Cap = 0.f;
        return;
    }
    if (!R.bCapWrote || !FMath::IsNearlyEqual(Move->MaxWalkSpeed, R.CapMine, .01f)) R.CapTheirs = Move->MaxWalkSpeed;
    if (R.CapTheirs <= Sprint + 1.f)
    {
        R.bCapWrote = false;
        R.Cap = Sprint;
        return;
    }
    R.Cap = FMath::Max(R.Cap, Sprint);
    if (Speed > R.Cap - 40.f) R.Cap += V.Rise * DeltaSeconds;
    else R.Cap = FMath::Max(Sprint, FMath::Min(R.Cap, Speed + 40.f));
    if (R.Cap >= R.CapTheirs)
    {
        if (R.bCapWrote) Move->MaxWalkSpeed = R.CapTheirs;
        R.bCapWrote = false;
        R.Cap = R.CapTheirs;
        return;
    }
    R.CapMine = R.Cap;
    Move->MaxWalkSpeed = R.CapMine;
    R.bCapWrote = true;
}
