#pragma once

#include "CoreMinimal.h"

class ACharacter;
class AGulfCharacter;
struct FPoseContext;

struct FPalmRun2GameIn
{
    float MeetArms = 0.f;
    float MeetT = -1.f;
    float MeetOut = 0.f;
    float MeetRel = 0.f;
    float MeetLeanIn = 0.f;
    float MeetStand = 0.f;
    int32 MeetKind = 0;
    int32 MeetSerial = 0;
    int32 Armed = 0;
    bool bMeetPalm[2] = { false, false };
    FVector MeetPalm[2] = { FVector::ZeroVector, FVector::ZeroVector };
    FVector MeetPalmN[2] = { FVector::ZeroVector, FVector::ZeroVector };
    float MeetHold = .30f, MeetEnd = .58f, MeetBodyIn = .07f, MeetChest = 15.f, MeetRock = 9.f, MeetDip = 8.f, MeetBack = 5.f, MeetNod = 12.f, MeetStep = .13f, MeetStagger = 36.f;
    float Hold = 0.f, HoldRock = 0.f;
    float LandT = -1.f;
    float LandIn = .07f, LandDown = .07f, LandUp = .30f, LandDip = 8.f, LandLean = 7.f, LandArms = 10.f;
    float Turn = 0.f;
    float TurnArms = 22.f, TurnDrop = 5.f, TurnTrack = .3f, TurnTip = .8f;

    bool bWalker = false;
    float HoldBack = 0.f;
    float TurnPlant = 0.f;
    float PlantFrom = .35f, PlantIn = 45.f, PlantAhead = 20.f, PlantMost = .32f, PlantReach = 56.f, PlantDrop = 12.f, PlantHurry = 7.f, PlantOuter = 24.f, PlantLean = 8.f, PlantUnder = 600.f;
    float WalkerLean = 0.f, WalkerAside = 0.f;

    float MeetKeep = 0.f;           // palm.Gait.Blocked: one hand stays at the wall while he pushes against it,
    int32 MeetKeepSide = 1;         // this one,
    float MeetKeepLow = 0.f;        // 1: it is lower than his chest, and both hands lie on top of it,
    float MeetOther = 1.f;          // the other one comes up as far as this,
    float MeetAhead = .5f;          // so far the body is there already in the first picture: half of it when he sprints, nothing when he strolls,
    float MeetStay = 0.f;           // and the shoes stay where they came down until he walks off
    bool bHipGives = false;         // what a leg cannot reach takes the hip down. Without it the shoe hangs in the air
    float WalkerArm = 0.f;          // 1: a person gets one forearm, that of his side, and it wipes him aside while they go past each other
};

namespace PalmRun2Game
{

    int32 Bits();

    int32 Gait(const ACharacter& Character, int32 Today, bool bSprintLoop, const FVector& LocalVelocity, float DeltaSeconds);

    void SpeedSet(AGulfCharacter& Hero);

    void CrouchAsked(AGulfCharacter& Hero);

    void Tick(AGulfCharacter& Hero, float DeltaSeconds);

    double Bank();
    double BankShift();
    double BankHead();

    float Out(float Today);

    double WallStride(float DeltaSeconds);

    bool LegsOnly(bool bWanted);

    void Rock(FPoseContext& Output);

    FPalmRun2GameIn In(const ACharacter* Owner);

    int32 Gait2(const ACharacter& Character, int32 Told, bool bLoopOnFeet, float DeltaSeconds);

    float Shown(const ACharacter& Character, float Speed);

    double Reach(const AActor* Owner, double Fixed, double Seconds);

    int32 AtThing(const ACharacter& Character);

    bool Held(const ACharacter& Character);

    void Why(const AActor* Owner, bool bGap, double Elapsed, float Dt, double Step, double Reach);
}
