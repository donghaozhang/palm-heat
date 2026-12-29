#include "PalmVehicleBoardingNewB.h"
#include "PalmCrashFx.h"
#include "PalmDoorAjar.h"
#include "PalmDoorSide.h"
#include "PalmMotion.h"
#include "PalmStagger.h"
#include "PalmVehicle.h"
#include "PalmVehicleCabin.h"
#include "GulfCharacter.h"
#include "Animation/AnimSequence.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/DelayedAutoRegister.h"
#include "Misc/Parse.h"

static int32 GPalmBoardNew = 0;
static FAutoConsoleVariableRef CVarPalmBoardNew(TEXT("palm.Board.New"), GPalmBoardNew,
    TEXT("The boarding at the car door. 0: today's sequence (default). 2: variant B, re-authored keys on today's machine, for the driver's door of his own Ronin and the player's male figure on level ground; everything else keeps today's sequence. Start switch -PalmBoardNew=b."));
static int32 GPalmBoardBodies = 1;
static FAutoConsoleVariableRef CVarPalmBoardBodies(TEXT("palm.Board.Bodies"), GPalmBoardBodies,
    TEXT("1: with palm.Board.New 2, the driver's door of every body of the pack is opened by its handle, stepped round and pulled shut, each by its own measures, and a walk round the whole car is no reason to do without. ")
    TEXT("0: only at the first Ronin of the street and from less than eleven metres, as before."));
static int32 GPalmBoardOut = 1;
static FAutoConsoleVariableRef CVarPalmBoardOut(TEXT("palm.Board.Out"), GPalmBoardOut,
    TEXT("1: with palm.Board.New 2 he also gets out at the left door by the keys of getting in, from the last to the first: pushes the leaf open by its pull, puts a foot on the street, rises by the window frame and shuts the door by its handle. 0: the plain blend back to standing, as before."));
static int32 GPalmBoardKerb = 1;
static FAutoConsoleVariableRef CVarPalmBoardKerb(TEXT("palm.Board.Kerb"), GPalmBoardKerb,
    TEXT("1: a kerb beside the car is no wall. The door there can be used, he steps down from the pavement to it, and when he gets out he ends up on the pavement with both feet. 0: a door with a kerb close by counts as blocked, as before."));
static int32 GPalmBoardBreak = 1;
static FAutoConsoleVariableRef CVarPalmBoardBreak(TEXT("palm.Board.Break"), GPalmBoardBreak,
    TEXT("1: when getting in or out is cut short, the door falls shut in half a second, and if he died he lies by the door where he was last seen. One line PALM_BOARDBREAK. 0: the door is shut in the same frame, and he lies where he stood when it began, as before."));
static int32 GPalmBoardGuest = 1;
static FAutoConsoleVariableRef CVarPalmBoardGuest(TEXT("palm.Board.Guest"), GPalmBoardGuest,
    TEXT("1: passengers, strangers at the wheel and policemen put one foot after the other from the ground over the sill, hold on to the window frame, and reach for the door as it comes in. 0: they glide into the seat, as before."));
static int32 GPalmBoardTouch = 1;
static FAutoConsoleVariableRef CVarPalmBoardTouch(TEXT("palm.Board.Touch"), GPalmBoardTouch,
    TEXT("1: at either door the palm lies on what it holds, fingers hooked under the flap of the handle, round the window frame, over the grip inside, flat on the skin to push the door shut, and the soles stand on the ground under each foot. One line PALM_DOORHANDS tells how far off both were. ")
    TEXT("0: the wrist stops short of the place and the soles hover, as before."));
static int32 GPalmBoardTilt = 1;
static FAutoConsoleVariableRef CVarPalmBoardTilt(TEXT("palm.Board.Tilt"), GPalmBoardTilt,
    TEXT("1: with palm.Board.Touch 1 a car that stands crooked, on a slope or with wheels on a kerb, by up to fifteen degrees, has the same way in and out as on level ground. On the street he stands upright, each shoe flat on the ground that is there, and goes over into the lean of the car on his way through the door. Getting out he ends with his soles on the ground. ")
    TEXT("0: from three degrees on it is the plain blend, and he ends four centimetres above the ground, as before."));
static int32 GPalmBoardElbow = 1;
static FAutoConsoleVariableRef CVarPalmBoardElbow(TEXT("palm.Board.Elbow"), GPalmBoardElbow,
    TEXT("1: while his hand is on the window frame the elbow stays behind and below the shoulder. 0: it points out and down, and at the low sports car it is thrown from behind him to before him within two frames, as before."));
static int32 GPalmBoardWrist = 1;
static FAutoConsoleVariableRef CVarPalmBoardWrist(TEXT("palm.Board.Wrist"), GPalmBoardWrist,
    TEXT("1: getting out, the hand on the door turns on its palm until his wrist is bent no further than a wrist goes, and takes a few pictures to come round the edge. 0: as it was"), ECVF_Default);
static int32 GPalmBoardLevel = 1;
static FAutoConsoleVariableRef CVarPalmBoardLevel(TEXT("palm.Board.Level"), GPalmBoardLevel,
    TEXT("1: getting out, once his hand lets go of the shut door he straightens up from there, and a heel that was up comes down along with the step. 0: he bends and sinks after the door while he walks away from it and shoots up at the end, and the hip drops by five centimetres in the picture a heel leaves the ground, as before."));
static int32 GPalmBoardFlat = 1;
static FAutoConsoleVariableRef CVarPalmBoardFlat(TEXT("palm.Board.Flat"), GPalmBoardFlat,
    TEXT("1: getting out, the shoes he ends on lie flat on the ground there. 0: as they are in his standing clip, the right one a centimetre up and two degrees askew."));
static int32 GPalmBoardMeet = 1;
static FAutoConsoleVariableRef CVarPalmBoardMeet(TEXT("palm.Board.Meet"), GPalmBoardMeet,
    TEXT("1: getting in, the figure takes him over with bones as long as his were in the picture before, and has its own length a quarter of a second later. 0: its own at once: hip, head and shoes jump by up to two centimetres, the shoe he runs on by ten."));
static int32 GPalmBoardWay = 1;
static FAutoConsoleVariableRef CVarPalmBoardWay(TEXT("palm.Board.Way"), GPalmBoardWay,
    TEXT("1: every step on the way to the door stands on the ground that is there, however much higher or lower than beside the car. 0: more than thirty centimetres off he walks at the height of the ground beside the car, through a slope or above it."));
static int32 GPalmBoardRoom = 1;
static FAutoConsoleVariableRef CVarPalmBoardRoom(TEXT("palm.Board.Room"), GPalmBoardRoom,
    TEXT("1: head and shoulders give way to the edge of the leaf where it swings past them, and the knees turn away from the inside of it. 0: they go into it by up to three centimetres, as before."));
static int32 GPalmBoardHandover = 1;
static FAutoConsoleVariableRef CVarPalmBoardHandover(TEXT("palm.Board.Handover"), GPalmBoardHandover,
    TEXT("1: out of the car he ends in the stance in which he stands there afterwards, and his first picture begins in the pose the figure had in its last. 0: he ends as he was when he got in, half risen from a landing or down off a kerb, and is himself from one picture to the next, as before."));
static int32 GPalmBoardFit = 1;
static FAutoConsoleVariableRef CVarPalmBoardFit(TEXT("palm.Board.Fit"), GPalmBoardFit,
    TEXT("1: one line PALM_BOARD_FIT for every getting in and out at a left door: how deep the leaf went into the figure and where, what was left under the roof and over the sill, how far the hand was off the door, by how many degrees the car stood crooked, and how far the shoes that stood were over the ground there, most and least. 0: none."));
static int32 GPalmBoardNewTrace = 0;
static FAutoConsoleVariableRef CVarPalmBoardNewTrace(TEXT("palm.Board.New.Trace"), GPalmBoardNewTrace,
    TEXT("1: one log line PALM_BNB per tick of an entry at the Ronin's driver door, on both routes (measurement only)."));

namespace
{
float NbRamp(float X, float From, float To)
{
    return FMath::SmoothStep(0.f, 1.f, FMath::Clamp((X - From) / FMath::Max(To - From, 1.e-5f), 0.f, 1.f));
}
FTransform NbMix(const FTransform& A, const FTransform& B, float Alpha)
{
    FTransform Out;
    Out.Blend(A, B, Alpha);
    return Out;
}
double NbLegSpan(double Femur, double Shin, double FlexDegrees)
{
    return FMath::Sqrt(Femur * Femur + Shin * Shin + 2. * Femur * Shin * FMath::Cos(FMath::DegreesToRadians(FlexDegrees)));
}
FQuat NbFrame(const FVector& Along, const FVector& Hinge)
{
    return FRotationMatrix::MakeFromXZ(Along, Hinge).ToQuat();
}

struct FNbKey { float T, V; };
struct FNbTrack
{
    TArray<FNbKey, TInlineAllocator<16>> K;
    void Add(float T, float V) { K.Add(FNbKey{T, V}); }
    float At(float T) const
    {
        const int32 N = K.Num();
        if (N == 0) return 0.f;
        if (N == 1 || T <= K[0].T) return K[0].V;
        if (T >= K[N - 1].T) return K[N - 1].V;
        int32 I = 0;
        while (I + 2 < N && T >= K[I + 1].T) ++I;
        const auto Secant = [this](int32 A) { return (K[A + 1].V - K[A].V) / FMath::Max(K[A + 1].T - K[A].T, 1.e-4f); };
        const auto Slope = [this, N, &Secant](int32 A)
        {
            if (A <= 0 || A >= N - 1) return 0.f;
            const float D0 = Secant(A - 1), D1 = Secant(A);
            if (D0 * D1 <= 0.f) return 0.f;
            const float H0 = K[A].T - K[A - 1].T, H1 = K[A + 1].T - K[A].T;
            const float W1 = 2.f * H1 + H0, W2 = H1 + 2.f * H0;
            return (W1 + W2) / (W1 / D0 + W2 / D1);
        };
        const float H = FMath::Max(K[I + 1].T - K[I].T, 1.e-4f), U = (T - K[I].T) / H;
        const float M0 = Slope(I), M1 = Slope(I + 1), U2 = U * U, U3 = U2 * U;
        return (2.f * U3 - 3.f * U2 + 1.f) * K[I].V + (U3 - 2.f * U2 + U) * H * M0 + (-2.f * U3 + 3.f * U2) * K[I + 1].V + (U3 - U2) * H * M1;
    }
};

struct FNbPiece { float T0 = 0.f, T1 = 0.f, Lift = 0.f; int32 Num = 0; FVector P[4]; float Fold = 0.f, Climb = 0.f; FVector Lies = FVector::UpVector, Rise = FVector::UpVector; };       // up or down a kerb by so much, how the ground lies where it ends, and which way the shoe is lifted
// The way of a shoe to the one place where it comes down. Up a kerb it goes up first and ahead then, down from one it goes ahead first.
FVector NbStride(const FVector& From, const FNbPiece& Pc, double U)
{
    FVector Way = Pc.P[0] - From;
    if (Pc.Climb == 0.f) return From + Way * U + Pc.Rise * (Pc.Lift * FMath::Sin(U * PI));
    Way -= Pc.Rise * Pc.Climb;
    const double Ahead = Pc.Climb > 0.f ? 1. - FMath::Cos(U * PI * .5) : FMath::Sin(U * PI * .5), Up = Pc.Climb > 0.f ? 1. - (1. - U) * (1. - U) * (1. - U) : U * U * U;
    return From + Way * Ahead + Pc.Rise * (Pc.Climb * Up + Pc.Lift * FMath::Sin(U * PI));
}
struct FNbFoot
{
    FVector Start = FVector::ZeroVector, Lies0 = FVector::UpVector;
    FQuat Rot0 = FQuat::Identity, RotSeat = FQuat::Identity;
    FQuat RefRot = FQuat::Identity;
    float First0 = 0.f, First1 = 0.f;

    FQuat Flat(float YawDegrees) const { return FQuat(FVector::UpVector, FMath::DegreesToRadians(YawDegrees - 90.f)) * RefRot; }
    FVector BallLocal = FVector(0, 14, -7);
    float Yaw0 = 0.f;
    float In0 = 0.f, In1 = 0.f;
    TArray<FNbPiece, TInlineAllocator<8>> Pieces;
    FNbTrack Yaw;
    FVector At(float T) const
    {
        FVector From = Start;
        for (const FNbPiece& Pc : Pieces)
        {
            if (T <= Pc.T0) return From;
            if (T >= Pc.T1) { From = Pc.P[Pc.Num - 1]; continue; }
            float U = NbRamp(T, Pc.T0, Pc.T1);

            if (Pc.Fold > 0.f) U = FMath::Lerp(U, FMath::Clamp((T - Pc.T0) / FMath::Max(Pc.T1 - Pc.T0, 1.e-5f), 0.f, 1.f), FMath::Min(.5f, Pc.Fold * 1.6f));
            if (Pc.Climb != 0.f) return NbStride(From, Pc, U);
            FVector Q[5];
            float L[5];
            Q[0] = From;
            L[0] = 0.f;
            const int32 Count = Pc.Num + 1;
            for (int32 I = 0; I < Pc.Num; ++I)
            {
                Q[I + 1] = Pc.P[I];
                L[I + 1] = L[I] + FMath::Max(.01f, float(FVector::Dist(Q[I], Q[I + 1])));
            }
            const float Way = U * L[Count - 1];
            int32 Seg = 0;
            while (Seg + 2 < Count && Way > L[Seg + 1]) ++Seg;
            const float H = L[Seg + 1] - L[Seg], V = (Way - L[Seg]) / H;
            const auto Tangent = [&Q, &L, Count](int32 A)
            {
                const int32 B = FMath::Max(A - 1, 0), C = FMath::Min(A + 1, Count - 1);
                return (Q[C] - Q[B]) / (L[C] - L[B]);
            };
            const FVector M0 = Tangent(Seg) * H, M1 = Tangent(Seg + 1) * H;
            const float V2 = V * V, V3 = V2 * V;
            FVector Out = Q[Seg] * (2.f * V3 - 3.f * V2 + 1.f) + M0 * (V3 - 2.f * V2 + V) + Q[Seg + 1] * (-2.f * V3 + 3.f * V2) + M1 * (V3 - V2);
            Out += Pc.Rise * (Pc.Lift * FMath::Sin(U * PI));
            return Out;
        }
        return From;
    }

    // How the ground lies under it: from the one place to the next.
    FVector Lies(float T) const
    {
        FVector From = Lies0;
        for (const FNbPiece& Pc : Pieces)
        {
            if (T <= Pc.T0) return From;
            if (T < Pc.T1) return FMath::Lerp(From, Pc.Lies, NbRamp(T, Pc.T0, Pc.T1)).GetSafeNormal();
            From = Pc.Lies;
        }
        return From;
    }

    float Moving(float T) const
    {
        for (const FNbPiece& Pc : Pieces) if (T > Pc.T0 && T < Pc.T1) return Pc.T0;
        return -1.f;
    }

    const FNbPiece* Piece(float T) const
    {
        for (const FNbPiece& Pc : Pieces) if (T > Pc.T0 && T < Pc.T1) return &Pc;
        return nullptr;
    }
};
struct FNbHold { float On, Off; FVector Grip, Pole; };
struct FNbPalm { FVector On = FVector::ZeroVector, Along = FVector::ForwardVector, Looks = -FVector::UpVector; };       // on the leaf: where the roots of the fingers lie, which way they go, which way the palm looks
struct FNbLegRig { FQuat ThighFromPlane = FQuat::Identity, CalfFromPlane = FQuat::Identity; float Femur = 0.f, Shin = 0.f; };

// A hand at rest: which way it is long, which way the palm looks, and how far it is from the wrist to the root of the middle finger.
struct FNbHandRig { FQuat Rest = FQuat::Identity; FVector Long = FVector::ForwardVector, Inner = -FVector::UpVector; float Reach = 0.f; };

// Somebody in a seat of the car.
struct FNbSat { TArray<FTransform> Bones; FTransform Root = FTransform::Identity, Shoe[2]; FVector Hip = FVector::ZeroVector, Head = FVector::ZeroVector, Hand[2] = {FVector::ZeroVector, FVector::ZeroVector}; };

double NbLegMost(const FNbLegRig& Rig) { return .98 * (double(Rig.Femur) + double(Rig.Shin)); }

// The street beside a car that stands crooked. The keys are written for a car on level ground. What they say goes for the height of his hands and his chest, so he fits the door as he does there; from that
// height it goes straight up and straight down, and not along the car. All of it in the car, with the door at the left.
constexpr double NbLevel = 105., NbKneesBack = 40., NbHeadOut = 20., NbHeadBack = 20., NbSooner = .1, NbTiltMost = .9659;       // cm, and fifteen degrees
struct FNbStreet
{
    bool bOn = false;
    FVector Up = FVector::UpVector, Back = FVector::ZeroVector;
    FQuat Tip = FQuat::Identity;            // from the up of the car to that

    void Set(const FVector& InUp)
    {
        bOn = true;
        Up = InUp.GetSafeNormal();
        Tip = FQuat::FindBetweenNormals(FVector::UpVector, Up);
        Back = FVector(Up.X < 0. ? Up.X * NbKneesBack : -Up.X * NbHeadBack, -FMath::Max(0., Up.Y) * NbHeadOut, 0.);        // nose down his knees come forward into the leaf, and where the car leans over to him its frame comes at his head: he stands so much further off
    }
    // From a place in the keys to where it is, and back.
    FVector Put(const FVector& P) const { return bOn ? FVector(P.X, P.Y, NbLevel) + Back + Up * (P.Z - NbLevel) : P; }
    FVector Key(const FVector& P) const
    {
        if (!bOn) return P;
        const double High = (P.Z - NbLevel) / Up.Z;
        return FVector(P.X - Back.X - Up.X * High, P.Y - Back.Y - Up.Y * High, NbLevel + High);
    }
};

struct FNbState
{
    TWeakObjectPtr<APalmVehicle> Car;
    bool bArmed = false, bPlanned = false;
    float LastT = 0.f;
    TWeakObjectPtr<APalmVehicle> Refused;
    float RefusedT = 0.f;

    float Duration = 2.5f;
    FNbTrack PelX, PelY, PelZ, Face, Door, TiltX, TiltY, Twist, GripLean, WTrunk, WArmL, WArmR, IkLegs, IkArmR, Nod;
    FNbTrack CurlL, CurlR, Brake, ArmsUp, Free, Yield;
    FNbFoot Foot[2];
    TArray<FNbHold, TInlineAllocator<4>> Holds;
    float ReachFrom = 0.f, WheelFrom = 0.f, WheelTo = 0.f, SwingOff = 0.f, RoofFrom = 0.f;
    bool bRun = false;
    FVector2D LastDir = FVector2D(-1.f, 0.f);

    int32 Finger[2][12] = {}, FingerNum[2] = {0, 0};
    uint8 FingerJoint[2][12] = {};
    FVector FingerAxis[2][12];
    FQuat FingerRest[2][12];

    bool bApproach = false;
    float ApproachDur = 0.f, V0 = 0.f;
    float V1 = 0.f;
    TArray<FVector2D, TInlineAllocator<6>> Way;
    TArray<float, TInlineAllocator<6>> WayLen;

    float Along(float T) const
    {
        const float U = FMath::Clamp(T / FMath::Max(ApproachDur, 1.e-3f), 0.f, 1.f), U2 = U * U, U3 = U2 * U;
        return WayLen.Last() * (3.f * U2 - 2.f * U3) + V0 * ApproachDur * (U3 - 2.f * U2 + U) + V1 * ApproachDur * (U3 - U2);
    }
    FVector2D WayRaw(float D, FVector2D& OutDir) const
    {
        const int32 N = Way.Num();
        int32 I = 0;
        while (I + 2 < N && D > WayLen[I + 1]) ++I;
        const float Segment = FMath::Max(WayLen[I + 1] - WayLen[I], .01f);
        OutDir = (Way[I + 1] - Way[I]) / Segment;
        return Way[I] + OutDir * FMath::Clamp(D - WayLen[I], 0.f, Segment);
    }

    FVector2D WayPoint(float D, FVector2D& OutDir) const
    {
        const float Total = WayLen.Last();
        D = FMath::Clamp(D, 0.f, Total);
        const float Round = FMath::Min3(30.f, D, Total - D);
        FVector2D Sum = FVector2D::ZeroVector, DirSum = FVector2D::ZeroVector, Dir;
        for (const float Off : {-1.f, -.5f, 0.f, .5f, 1.f})
        {
            Sum += WayRaw(D + Off * Round, Dir);
            DirSum += Dir;
        }
        OutDir = DirSum.GetSafeNormal();
        return Sum / 5.f;
    }
    FVector SeatHand[2] = {FVector::ZeroVector, FVector::ZeroVector};
    FVector SeatAim[2] = {FVector::ForwardVector, FVector::ForwardVector}, StoodAim[2] = {FVector::ZeroVector, FVector::ZeroVector};      // where his knees point: seated, and as he stood, in his own space

    TArray<FTransform> Neutral;
    bool bSettle = false;
    float SettleFrom = 0.f, SettleTo = 0.f;
    FNbLegRig Rig[2];
    float Straight[2] = {.98f, .98f};           // how straight his legs are where he stands, of their whole length
    float HisFemur[2] = {0.f, 0.f}, HisShin[2] = {0.f, 0.f};         // he is moved by bones that are not as long as the figure's own
    float Owed[2] = {0.f, 0.f}, OwedAt[2] = {0.f, 0.f}, Sinks[2] = {0.f, 0.f};            // by how much the hip is down for a shoe that stands, when that was, and how fast it goes
    bool bFlies[2] = {false, false};            // the shoe that is in the air when he starts
    float ArmLen = 55.f, UpperArm = 28.f;

    struct FHeel { float Deg = 0.f; FVector Axis = FVector::RightVector, Offset = FVector::ZeroVector; };
    TArray<FHeel, TInlineAllocator<8>> Heels[2], Tips[2];   // on the way out: how far each heel is up where its step began, which the keys reach last, and where the step came down
    bool bOut = false, bShut = false;

    // At the right door all of this happens in the mirror, as if it were the left one; Apply turns the figure back at the end. By that door he sits beside the wheel first, and then moves across to it.
    bool bRight = false;
    FPalmDoorSide::FHalves Halves;
    FTransform Start = FTransform::Identity;
    TArray<FTransform> Stood, Seated;
    FVector Hinge = FVector::ZeroVector;
    FBox Leaf = FBox(FVector::ZeroVector, FVector::ZeroVector);
    FNbHandRig HandRig[2];
    FNbSat Beside, Wheel;

    bool bTouch = false;
    FNbPalm Palms[4];
    float ToeLate = 0.f, Tug = 0.f, DoorFrom = 0.f;         // how long he pulls at the flap before the door gives, and when it does
    FTransform Hung = FTransform::Identity;     // how the body hung on its springs when the places on the street were measured
    FNbStreet Street;
    float InFrom = 0.f, InTo = 0.f;             // from when to when he goes over from the street into the lean of the car
    float Odd = 0.f;                            // 0: car and street are as the keys have it

    FVector HeelOffset[2] = {FVector::ZeroVector, FVector::ZeroVector}, HeelAxis[2] = {FVector::RightVector, FVector::RightVector};
    float HeelDeg[2] = {0.f, 0.f};
    float Gap = 0.f, Deficit = 0.f, Lean = 0.f, Drop = 0.f, Down = 0.f;
    float LetLean = 0.f, LetDown = 0.f;         // on the way out: how far he is bent and down in the knees for the door where his hand lets go of it
    int32 Hold = -1;
    bool bStands[2] = {false, false};

    FVector Ask[2] = {FVector::ZeroVector, FVector::ZeroVector};
    bool bAir[2] = {false, false};

    TArray<FTransform> Stand;
    FNbTrack Bob;
    float FlightTo = 0.f;
    FVector Via = FVector(-12., -84., 92.), KneesIn[2] = {FVector(.15, -.7, .7), FVector(.1, .8, .6)};
};
FNbState GNb;
TWeakObjectPtr<const APalmVehicle> GNbHeard;

const FVector NbElbowIn(-.45, .75, -1.);
struct FNbTail { TWeakObjectPtr<APalmVehicle> Car; float T = 0.f; FVector From = FVector::ZeroVector, To = FVector::ZeroVector, Pole = FVector(-.3f, -.6f, -1.f); FNbPalm Palm; FNbHandRig Rig; };
FNbTail GNbTail;
// Between the grip inside and the wheel, on the way in and on the way out.
void NbLetsGo(const FNbState& S, const FTransform& LeafT)
{
    GNbTail = FNbTail();
    GNbTail.From = LeafT.TransformPosition(S.Holds[3].Grip);
    GNbTail.To = S.SeatHand[0];
    GNbTail.Pole = S.Holds[3].Pole;
    if (!S.bTouch) return;
    GNbTail.Pole = NbElbowIn;
    GNbTail.Rig = S.HandRig[0];
    GNbTail.Palm = {LeafT.TransformPosition(S.Palms[3].On), LeafT.TransformVectorNoScale(S.Palms[3].Along), LeafT.TransformVectorNoScale(S.Palms[3].Looks)};
}

struct FNbFalls { TWeakObjectPtr<APalmVehicle> Car; float Side = -1.f, From = 0.f, T = 0.f, Set = 0.f; TWeakObjectPtr<AGulfCharacter> Lies; TWeakObjectPtr<AActor> Shell, Street; TSet<FIntPoint> Paved; FVector Laid = FVector::ZeroVector, Hip = FVector::ZeroVector; FTransform Stood, First, Rode; double Flung = 0., Deep = 0., Over = 0.; double Most = 0., Low = 0.; float Lain = 0.f, When = 0.f, Long = 0.f; };        // not before he who lies in it is gone
FNbFalls GNbFalls;

float NbAjar(const UStaticMeshComponent& Door) { return PalmDoorAjar::Of(Door); }        // as SetDoorOpening has it

struct FNbTouch { float Miss[4] = {0.f, 0.f, 0.f, 0.f}, Sole[2] = {0.f, 0.f}, Slip = 0.f, Over = -99.f, Under = 99.f; };         // of one getting in or out, the worst of it
FNbTouch GNbTouch;
#define NB_POINTS
#include "PalmVehicleBoardingNewB.inl"
#undef NB_POINTS

// What the keys of the Muscle's door become at another body. They are kept as they are written: on the street they move with the rear edge
// of the door, inside with the seat, and between the two they go over from the one to the other.
struct FNbBody
{
    const TCHAR* Key;
    FVector Handle, Corner, Frame, Pull;        // where the hand is on the leaf: outside, round the edge behind it, up the window frame, inside
    float Open;                                 // degrees, as far as he opens it
    float RoofZ, RoofX, RoofSlope;              // the top of the doorway: level back from RoofX, ahead of it down to the windscreen
    float Belt, FrameIn;                        // of the leaf: where the window begins, and how far in the frame leans up there
    float Ahead, Rise;                          // the first foot goes in that much further ahead, the hip climbs that much onto a high floor
    float Fore, Round;                          // where the pillar is close behind the seat he leans ahead by Fore degrees, his hip Round further ahead, until head and shoulders are past it
    float Lift, Bow;                            // from the one front seat to the other: so high over what is between them, and bent ahead so far
    FVector Touch[5];                           // the roots of his fingers: before the flap of the handle, behind it at the edge, up the window frame, over the grip inside, and on the skin where he pushes it shut
    FVector Off;                                // from that last one, for the hand that turned on its palm there: up off the handle, and out by what its fingers went into the skin
};
const FNbBody NbBodies[] = {
    {TEXT("pack:Muscle"), NbGripHandle, NbGripCorner, NbGripFrame, NbGripPull, 45.f, 121.5f, -5.f, .55f, 35.1f, -24.2f, 0.f, 0.f, 0.f, 0.f, 5.f, 38.f,
        {FVector(118.5, 3.4, 22.8), FVector(129., 2.5, 31.), FVector(134., -26.2, 62.), FVector(69., -18.5, 13.1), FVector(122., .6, 27.)}, FVector(0., .6, 1.)},
    {TEXT("pack:Sedan"), FVector(90., 2.4, 14.3), FVector(105., 1.5, 28.), FVector(107., -16., 48.), FVector(78., -15.5, -4.8), 57.f, 142.5f, 32.f, .89f, 27.f, -24.4f, 14.f, 0.f, 28.f, 6.f, 5.f, 28.f,
        {FVector(86.5, 4.8, 12.7), FVector(102., 1.5, 23.), FVector(106.2, -17.8, 48.), FVector(72.5, -17.4, -.6), FVector(99., 1.6, 14.)}, FVector(0., .6, 4.)},
    {TEXT("pack:Hatchback"), FVector(92., 4.2, 9.2), FVector(108., 1.5, 26.), FVector(110.5, -13., 50.), FVector(78., -14., -7.), 55.f, 143.f, 7.5f, .69f, 22.f, -23.5f, 10.f, 0.f, 16.f, 6.f, 5.f, 26.f,
        {FVector(88.5, 6.3, 7.1), FVector(105., 2., 23.), FVector(109.5, -14., 48.), FVector(69.5, -15.9, -3.4), FVector(101., 3., 14.)}, FVector(0., .6, 3.)},
    {TEXT("pack:Pickup"), FVector(91., 6.7, 1.), FVector(104., 2., 22.), FVector(106.5, -8., 34.), FVector(78., -15.5, -4.7), 55.f, 181.f, 54.f, 1.f, 27.f, -18.f, 28.f, 10.f, 0.f, 0.f, 6.f, 18.f,
        {FVector(85., 7.7, .1), FVector(103., 0., 22.), FVector(105.6, -10.4, 34.), FVector(70.5, -17.5, -.8), FVector(98., 1.8, 13.)}, FVector(0., 0., 0.)},
    {TEXT("pack:SUV"), FVector(91., 6.7, 1.), FVector(104., 2., 22.), FVector(106.5, -8., 34.), FVector(78., -15.5, -4.7), 55.f, 181.f, 32.2f, 1.f, 27.f, -18.f, 28.f, 10.f, 0.f, 0.f, 6.f, 18.f,
        {FVector(85., 7.7, .1), FVector(103., 0., 22.), FVector(105.6, -10.4, 34.), FVector(70.5, -17.5, -.8), FVector(98., 1.8, 13.)}, FVector(0., 0., 0.)}};

// How the left hand lies there: which way the fingers go and the palm looks, on the leaf (from the hinge back, outward, up), and how far the three joints of a finger are bent.
struct FNbGrasp { FVector Along, Looks; float Bent[3]; };
const FNbGrasp NbGrasps[6] = {
    {FVector(-.2, -.95, -.15), FVector(0., 0., 1.), {-4.f, 58.f, 8.f}},            // in below the flap and up behind it
    {FVector(-.84, .54, .1), FVector(-.54, -.84, 0.), {8.f, 14.f, 8.f}},            // along the skin, past the edge
    {FVector(.84, .5, .12), FVector(-.5, .84, 0.), {38.f, 66.f, 45.f}},             // round the upright from inside, thumb up
    {FVector(-.6, .75, -.25), FVector(-.2, -.25, -1.), {26.f, 74.f, 45.f}},         // over the grip, down between it and the panel
    {FVector(-.53, -.2, .82), FVector(0., -1., 0.), {-9.f, -4.f, 0.f}},             // the heel of the hand off the skin a little, the fingers flat on it
    {FVector(.12, .98, .15), FVector(-1., .1, 0.), {60.f, 30.f, 10.f}}};            // round the rear edge from inside, the fingers on the skin
inline bool NbTilts() { return GPalmBoardTilt != 0 && GPalmBoardTouch != 0 && GPalmBoardBodies != 0; }
inline double NbLeans(double UpZ) { return FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(UpZ, -1., 1.))); }
inline int32 NbGraspAt(int32 Place, bool bOut) { return bOut && Place < 2 ? 4 + Place : Place; }
const FNbBody* NbBodyOf(const FPalmPackRow* Row)
{
    if (Row)
        for (const FNbBody& Body : NbBodies)
            if (FCString::Strcmp(Row->Body, Body.Key) == 0) return &Body;
    return nullptr;
}

// How deep a ball at L, on the leaf, is in the metal, less than nothing if it is clear, and which way is out. Below the belt that is the panel, above it the thin frame that leans in.
double NbInLeaf(const FNbBody& Body, const FBox& Box, const FVector& L, double Radius, FVector* OutWay = nullptr)
{
    const bool bFrame = L.Z > Body.Belt;
    const double Middle = bFrame ? -3. + (Body.FrameIn + 3.) * FMath::Clamp((L.Z - Body.Belt) / FMath::Max(1., Box.Max.Z - Body.Belt), 0., 1.) : -6., Half = bFrame ? 2.5 : 8.;
    const FVector Near(FMath::Clamp(L.X, Box.Min.X, Box.Max.X), FMath::Clamp(L.Y, Middle - Half, Middle + Half), FMath::Clamp(L.Z, Box.Min.Z, Box.Max.Z)), Off = L - Near;
    if (OutWay) *OutWay = Off.IsNearlyZero() ? FVector(0., L.Y < Middle ? -1. : 1., 0.) : Off.GetSafeNormal();
    return Radius - Off.Size();
}

// From the Muscle's door to this one, for what moves with the rear edge of the leaf.
FVector2D NbEdge(const FNbBody& Body, const FVector& Hinge, const FBox& Leaf)
{
    return &Body == &NbBodies[0] ? FVector2D::ZeroVector : FVector2D(Hinge.X - Leaf.Max.X + 76.2, Hinge.Y + 89.77);
}

// Straight up with both arms hanging.
TArray<FTransform> NbUpright(UPoseableMeshComponent* Rider, const FReferenceSkeleton& Ref)
{
    const TArray<FTransform> Keep = Rider->BoneSpaceTransforms;
    Rider->BoneSpaceTransforms = Ref.GetRefBonePose();
    for (int32 Arm = 0; Arm < 2; ++Arm)
    {
        const FName Upper = Arm == 0 ? TEXT("upperarm_l") : TEXT("upperarm_r"), Hand = Arm == 0 ? TEXT("hand_l") : TEXT("hand_r");
        FTransform Shoulder = Rider->GetBoneTransformByName(Upper, EBoneSpaces::ComponentSpace);
        const FVector Now = (Rider->GetBoneTransformByName(Hand, EBoneSpaces::ComponentSpace).GetLocation() - Shoulder.GetLocation()).GetSafeNormal();
        const FVector Hung = FVector(Shoulder.GetLocation().X > 0. ? .10 : -.10, .10, -1.).GetSafeNormal();
        Shoulder.SetRotation((FQuat::FindBetweenNormals(Now, Hung) * Shoulder.GetRotation()).GetNormalized());
        Rider->SetBoneTransformByName(Upper, Shoulder, EBoneSpaces::ComponentSpace);
    }
    const TArray<FTransform> Out = Rider->BoneSpaceTransforms;
    Rider->BoneSpaceTransforms = Keep;
    return Out;
}

// The way out: this many seconds of keys at the end go at their own pace, the rest faster by that much.
constexpr float NbOutLast = .5f, NbOutPace = 1.45f;

// From the seat by the right door to the one at the wheel.
constexpr float NbSlideSeconds = 1.45f, NbSlideOutSeconds = 1.05f, NbCrown = 19.f;       // and from the root of his head to the top of the cap

// The worst of one entry, for its line in the log.
struct FNbFit
{
    TWeakObjectPtr<APalmVehicle> Car;
    float Leaf = -99.f, Roof = 99.f, Sill = 99.f, Hand = 0.f, LastT = -1.f, LeafAt = 0.f;
    const TCHAR* Where = TEXT("-");
};
FNbFit GNbFit;
float GNbSpeed[2] = {0.f, 0.f};
TWeakObjectPtr<APalmVehicle> GNbOldCar;
float GNbOldT = -1.f;

bool GNbCamOn = false;
FVector GNbCamAt = FVector::ZeroVector;
FRotator GNbCamRot = FRotator::ZeroRotator;
float GNbCamFov = 40.f;

USkeletalMeshComponent* NbOutfit(const ACharacter* Character)
{
    TInlineComponentArray<USkeletalMeshComponent*> Meshes(Character);
    for (auto* Mesh : Meshes)
        if (Mesh->GetFName() == TEXT("Outfit") && Mesh->GetSkeletalMeshAsset()) return Mesh;
    return Character->GetMesh();
}

void NbLimb(UPoseableMeshComponent* Rider, FName Upper, FName Lower, FName Tip, const FVector& Target, const FVector& Pole, float Weight)
{
    constexpr auto Space = EBoneSpaces::ComponentSpace;
    const int32 UpperIndex = Rider->GetBoneIndex(Upper), LowerIndex = Rider->GetBoneIndex(Lower);
    if (UpperIndex == INDEX_NONE || LowerIndex == INDEX_NONE || Rider->GetBoneIndex(Tip) == INDEX_NONE || Weight <= .0001f) return;
    const FTransform Local = Rider->GetRelativeTransform();
    const FTransform UpperBefore = Rider->BoneSpaceTransforms[UpperIndex], LowerBefore = Rider->BoneSpaceTransforms[LowerIndex];
    FTransform A = Rider->GetBoneTransformByName(Upper, Space), B = Rider->GetBoneTransformByName(Lower, Space);
    const FVector Origin = A.GetLocation(), Mid = B.GetLocation(), End = Rider->GetBoneTransformByName(Tip, Space).GetLocation();
    const double First = FVector::Distance(Origin, Mid), Second = FVector::Distance(Mid, End);
    if (First < 1. || Second < 1.) return;
    const FVector Goal = Local.InverseTransformPosition(Target);
    const FVector Dir = (Goal - Origin).GetSafeNormal();
    const double Length = FMath::Clamp(FVector::Distance(Goal, Origin), FMath::Abs(First - Second) + .01, First + Second - .01);
    const double Along = (First * First + Length * Length - Second * Second) / (2. * Length);
    const FVector Side = FVector::VectorPlaneProject(Local.InverseTransformVectorNoScale(Pole), Dir).GetSafeNormal();
    const FVector Bend = Origin + Dir * Along + Side * FMath::Sqrt(FMath::Max(0., First * First - Along * Along));
    A.SetRotation(FQuat::FindBetweenNormals((Mid - Origin).GetSafeNormal(), (Bend - Origin).GetSafeNormal()) * A.GetRotation());
    Rider->SetBoneTransformByName(Upper, A, Space);
    B = Rider->GetBoneTransformByName(Lower, Space);
    const FVector Start = B.GetLocation();
    const FVector Desired = (Origin + Dir * Length - Start).GetSafeNormal();
    B.SetRotation(FQuat::FindBetweenNormals((Rider->GetBoneTransformByName(Tip, Space).GetLocation() - Start).GetSafeNormal(), Desired) * B.GetRotation());
    Rider->SetBoneTransformByName(Lower, B, Space);
    if (Weight < 1.f)
    {
        Rider->BoneSpaceTransforms[UpperIndex] = NbMix(UpperBefore, Rider->BoneSpaceTransforms[UpperIndex], Weight);
        Rider->BoneSpaceTransforms[LowerIndex] = NbMix(LowerBefore, Rider->BoneSpaceTransforms[LowerIndex], Weight);
        Rider->MarkRefreshTransformDirty();
    }
}

// Who stands has his legs all but straight, and so they are in his first and his last picture. In between the knees stay a little bent.
double NbLegMost(const FNbState& S, int32 Leg, float T)
{
    return FMath::Lerp(double(S.Straight[Leg]), .98, double(NbRamp(T, 0.f, .3f))) * (double(S.Rig[Leg].Femur) + double(S.Rig[Leg].Shin));
}

const FName NbLegNames[2][3] = {{TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l")}, {TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r")}};

void NbLeg(UPoseableMeshComponent* Rider, const FNbLegRig& Rig, int32 Leg, const FTransform& Shoe, const FVector& KneeForward, float Weight, double Most = 0.)
{
    if (Weight <= .0001f || Rig.Femur < 1.f || Rig.Shin < 1.f) return;
    constexpr auto Space = EBoneSpaces::ComponentSpace;
    const FName* N = NbLegNames[Leg];
    const int32 Id[] = {Rider->GetBoneIndex(N[0]), Rider->GetBoneIndex(N[1]), Rider->GetBoneIndex(N[2])};
    const FTransform Before[] = {Rider->BoneSpaceTransforms[Id[0]], Rider->BoneSpaceTransforms[Id[1]], Rider->BoneSpaceTransforms[Id[2]]};
    const FTransform Root = Rider->GetRelativeTransform();
    const FVector Hip = Rider->GetBoneTransformByName(N[0], Space).GetLocation();
    const FVector Ray = Root.InverseTransformPosition(Shoe.GetLocation()) - Hip;
    if (Ray.IsNearlyZero()) return;
    const FVector Down = Ray.GetSafeNormal();
    const FVector Forward = Root.InverseTransformVectorNoScale(KneeForward).GetSafeNormal();
    FVector Bend = FVector::VectorPlaneProject(Forward, Down);
    if (Bend.SizeSquared() < .015)
    {
        const FVector Up = Root.InverseTransformVectorNoScale(FVector::UpVector);
        Bend += FVector::VectorPlaneProject(Up, Down).GetSafeNormal() * .15;
    }
    Bend.Normalize();
    const FVector Hinge = FVector::CrossProduct(Bend, Down).GetSafeNormal();
    const double Reach = FMath::Clamp(Ray.Size(), NbLegSpan(Rig.Femur, Rig.Shin, 146.), Most > 0. ? Most : NbLegMost(Rig));
    const double First = Rig.Femur, Second = Rig.Shin;
    const double Along = (First * First + Reach * Reach - Second * Second) / (2. * Reach);
    const FVector Mid = Down * Along + Bend * FMath::Sqrt(FMath::Max(0., First * First - Along * Along));
    const FQuat Rotations[] = {NbFrame(Mid, Hinge) * Rig.ThighFromPlane, NbFrame(Down * Reach - Mid, Hinge) * Rig.CalfFromPlane, Root.GetRotation().Inverse() * Shoe.GetRotation()};
    for (int32 I = 0; I < 3; ++I)
    {
        FTransform T = Rider->GetBoneTransformByName(N[I], Space);
        T.SetRotation(Rotations[I].GetNormalized());
        Rider->SetBoneTransformByName(N[I], T, Space);
    }
    if (Weight < 1.f)
    {
        for (int32 I = 0; I < 3; ++I) Rider->BoneSpaceTransforms[Id[I]] = NbMix(Before[I], Rider->BoneSpaceTransforms[Id[I]], Weight);
        Rider->MarkRefreshTransformDirty();
    }
}

// The hand lies on a place, given in the space of the car: the root of the fingers on it, they go that way and the palm looks that way. The sleeve turns along, most of it near the wrist.
void NbHand(UPoseableMeshComponent* Rider, const FNbHandRig& Rig, int32 Hand, const FVector& On, const FVector& Fingers, const FVector& Palm, const FVector& Pole, float Weight)
{
    static const FName Names[2][5] = {{TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l"), TEXT("lowerarm_twist_01_l"), TEXT("lowerarm_twist_02_l")},
        {TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r"), TEXT("lowerarm_twist_01_r"), TEXT("lowerarm_twist_02_r")}};
    constexpr auto Space = EBoneSpaces::ComponentSpace;
    const FName* N = Names[Hand];
    const FVector Along = Fingers.GetSafeNormal(), Looks = FVector::VectorPlaneProject(Palm, Along).GetSafeNormal();
    if (Weight <= .0001f || Along.IsNearlyZero() || Looks.IsNearlyZero()) return;
    NbLimb(Rider, N[0], N[1], N[2], On - Along * Rig.Reach * .9 - Looks * 3.2, Pole, Weight);
    if (Rig.Reach <= 0.f) return;
    const FTransform Root = Rider->GetRelativeTransform();
    FTransform Wrist = Rider->GetBoneTransformByName(N[2], Space);
    const FQuat Want = NbFrame(Root.InverseTransformVectorNoScale(Along), Root.InverseTransformVectorNoScale(Looks)) * NbFrame(Rig.Long, Rig.Inner).Inverse() * Rig.Rest;
    Wrist.SetRotation(FQuat::Slerp(Wrist.GetRotation(), Want.GetNormalized(), FMath::Min(Weight, 1.f)).GetNormalized());
    Rider->SetBoneTransformByName(N[2], Wrist, Space);
    const USkeletalMesh* Mesh = Cast<USkeletalMesh>(Rider->GetSkinnedAsset());
    const int32 Bone = Rider->GetBoneIndex(N[2]);
    if (!Mesh || Bone == INDEX_NONE || !Mesh->GetRefSkeleton().GetRefBonePose().IsValidIndex(Bone)) return;
    const TArray<FTransform>& Rest = Mesh->GetRefSkeleton().GetRefBonePose();
    const FVector Fore = Rest[Bone].GetLocation();
    const double Long = Fore.Size(), Roll = FMath::UnwindRadians((Rider->BoneSpaceTransforms[Bone].GetRotation() * Rest[Bone].GetRotation().Inverse()).GetTwistAngle(Fore.GetSafeNormal()));
    for (int32 I = 3; I < 5 && Long > 1.; ++I)
        if (const int32 Twist = Rider->GetBoneIndex(N[I]); Twist != INDEX_NONE)
            Rider->BoneSpaceTransforms[Twist].SetRotation((FQuat(Fore.GetSafeNormal(), Roll * FMath::Clamp(FVector::DotProduct(Rest[Twist].GetLocation(), Fore) / (Long * Long), 0., 1.) * Weight) * Rest[Twist].GetRotation()).GetNormalized());
    Rider->MarkRefreshTransformDirty();
}

FTransform NbBoneIn(const FReferenceSkeleton& Ref, const TArray<FTransform>& Bones, FName Name, const FTransform& Root = FTransform::Identity)
{
    FTransform T = FTransform::Identity;
    for (int32 P = Ref.FindBoneIndex(Name); P != INDEX_NONE; P = Ref.GetParentIndex(P)) T = T * Bones[P];
    return T * Root;
}

bool NbRigLeg(const FReferenceSkeleton& Ref, int32 Leg, FNbLegRig& Out)
{
    for (const FName Name : NbLegNames[Leg]) if (Ref.FindBoneIndex(Name) == INDEX_NONE) return false;
    const TArray<FTransform>& Rest = Ref.GetRefBonePose();
    const FTransform A = NbBoneIn(Ref, Rest, NbLegNames[Leg][0]), B = NbBoneIn(Ref, Rest, NbLegNames[Leg][1]), C = NbBoneIn(Ref, Rest, NbLegNames[Leg][2]);
    const FVector Femur = B.GetLocation() - A.GetLocation(), Shin = C.GetLocation() - B.GetLocation();
    const FVector Normal = FVector::CrossProduct(FVector::YAxisVector, C.GetLocation() - A.GetLocation()).GetSafeNormal();
    Out.Femur = float(Femur.Size());
    Out.Shin = float(Shin.Size());
    Out.ThighFromPlane = NbFrame(Femur, Normal).Inverse() * A.GetRotation();
    Out.CalfFromPlane = NbFrame(Shin, Normal).Inverse() * B.GetRotation();
    return Out.Femur >= 10.f && Out.Shin >= 10.f;
}

const FName NbFingerNames[2][12] = {
    {TEXT("index_01_l"), TEXT("index_02_l"), TEXT("index_03_l"), TEXT("middle_01_l"), TEXT("middle_02_l"), TEXT("middle_03_l"),
     TEXT("ring_01_l"), TEXT("ring_02_l"), TEXT("ring_03_l"), TEXT("pinky_01_l"), TEXT("pinky_02_l"), TEXT("pinky_03_l")},
    {TEXT("index_01_r"), TEXT("index_02_r"), TEXT("index_03_r"), TEXT("middle_01_r"), TEXT("middle_02_r"), TEXT("middle_03_r"),
     TEXT("ring_01_r"), TEXT("ring_02_r"), TEXT("ring_03_r"), TEXT("pinky_01_r"), TEXT("pinky_02_r"), TEXT("pinky_03_r")}};

// Which way the fingers bend comes out in OutCurl.
bool NbRigHand(const FReferenceSkeleton& Ref, int32 Hand, FNbHandRig& Out, FVector& OutCurl)
{
    const FName HandName = Hand == 0 ? TEXT("hand_l") : TEXT("hand_r");
    if (Ref.FindBoneIndex(NbFingerNames[Hand][0]) == INDEX_NONE || Ref.FindBoneIndex(NbFingerNames[Hand][9]) == INDEX_NONE || Ref.FindBoneIndex(HandName) == INDEX_NONE) return false;
    const auto RefAt = [&Ref](FName Name) { return NbBoneIn(Ref, Ref.GetRefBonePose(), Name); };
    const FVector Wrist = RefAt(HandName).GetLocation(), First = RefAt(NbFingerNames[Hand][0]).GetLocation(), Last = RefAt(NbFingerNames[Hand][9]).GetLocation();
    const FVector Along = (.5 * (First + Last) - Wrist).GetSafeNormal();
    FVector Palm = FVector::CrossProduct(First - Wrist, Last - Wrist).GetSafeNormal();
    if (Palm.Z > 0.) Palm = -Palm;
    OutCurl = FVector::CrossProduct(Along, Palm).GetSafeNormal();
    if (OutCurl.IsNearlyZero()) return false;
    Out = {RefAt(HandName).GetRotation(), Along, Palm, float(FVector::Dist(RefAt(NbFingerNames[Hand][3]).GetLocation(), Wrist))};
    return true;
}

// The thumb of the left hand, turned at its root until the tip points at a place.
void NbThumb(UPoseableMeshComponent* Rider, const FVector& At, float Weight)
{
    constexpr auto Space = EBoneSpaces::ComponentSpace;
    if (Weight < .01f || Rider->GetBoneIndex(TEXT("thumb_01_l")) == INDEX_NONE || Rider->GetBoneIndex(TEXT("thumb_03_l")) == INDEX_NONE) return;
    FTransform Root = Rider->GetBoneTransformByName(TEXT("thumb_01_l"), Space);
    const FVector Mid = Rider->GetBoneTransformByName(TEXT("thumb_02_l"), Space).GetLocation(), Last = Rider->GetBoneTransformByName(TEXT("thumb_03_l"), Space).GetLocation(), From = Root.GetLocation();
    const FQuat Turn = FQuat::FindBetweenNormals((Last + (Last - Mid).GetSafeNormal() * 2.6 - From).GetSafeNormal(), (Rider->GetRelativeTransform().InverseTransformPosition(At) - From).GetSafeNormal());
    Root.SetRotation((FQuat::Slerp(FQuat::Identity, Turn, FMath::Min(Weight, 1.f)) * Root.GetRotation()).GetNormalized());
    Rider->SetBoneTransformByName(TEXT("thumb_01_l"), Root, Space);
}

FNbSat NbSatNow(UPoseableMeshComponent* Rider)
{
    FNbSat Out;
    Out.Bones = Rider->BoneSpaceTransforms;
    Out.Root = Rider->GetRelativeTransform();
    const auto At = [&](const TCHAR* Name) { return Rider->GetBoneTransformByName(Name, EBoneSpaces::ComponentSpace) * Out.Root; };
    Out.Hip = At(TEXT("pelvis")).GetLocation();
    Out.Head = At(TEXT("head")).GetLocation();
    Out.Hand[0] = At(TEXT("hand_l")).GetLocation();
    Out.Hand[1] = At(TEXT("hand_r")).GetLocation();
    Out.Shoe[0] = At(TEXT("foot_l"));
    Out.Shoe[1] = At(TEXT("foot_r"));
    return Out;
}

float NbOpeningTop(float X)
{
    static const float Xs[] = {-15.f, -10.f, -5.f, 0.f, 5.f, 10.f, 15.f, 20.f, 25.f};
    static const float Zs[] = {122.f, 121.5f, 121.f, 119.5f, 117.5f, 115.f, 112.5f, 109.5f, 106.5f};
    if (X <= Xs[0]) return Zs[0];
    const int32 Count = int32(UE_ARRAY_COUNT(Xs));
    for (int32 I = 1; I < Count; ++I)
        if (X <= Xs[I]) return FMath::Lerp(Zs[I - 1], Zs[I], (X - Xs[I - 1]) / (Xs[I] - Xs[I - 1]));
    return Zs[Count - 1];
}
}

struct FPalmBoardNewBStart
{
    static void Run()
    {
        FString Value;
        const bool bLine = FParse::Value(FCommandLine::Get(), TEXT("-PalmBoardNew="), Value);
        if (bLine) CVarPalmBoardNew->Set(Value.Equals(TEXT("b"), ESearchCase::IgnoreCase) || Value == TEXT("2") ? 2 : 0, ECVF_SetByCommandline);
        FWorldDelegates::OnWorldPostActorTick.AddStatic(&FPalmBoardNewB::WorldTick);
        UE_LOG(LogTemp, Display, TEXT("PALM_BOARDNEW value=%d from=%s"), GPalmBoardNew, bLine ? TEXT("command-line") : TEXT("default"));
    }
};
static FDelayedAutoRegisterHelper GPalmBoardNewStart(EDelayedRegisterRunPhase::EndOfEngineInit, [] { FPalmBoardNewBStart::Run(); });

static FAutoConsoleCommand GPalmBoardStandCam(TEXT("palm.Board.StandCam"),
    TEXT("The stand's fixed camera: palm.Board.StandCam <x> <y> <z> <pitch> <yaw> <fov> (world), or off."),
    FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
    {
        if (Args.Num() >= 6)
        {
            GNbCamAt = FVector(FCString::Atof(*Args[0]), FCString::Atof(*Args[1]), FCString::Atof(*Args[2]));
            GNbCamRot = FRotator(FCString::Atof(*Args[3]), FCString::Atof(*Args[4]), 0.f);
            GNbCamFov = FMath::Clamp(FCString::Atof(*Args[5]), 5.f, 120.f);
            GNbCamOn = true;
        }
        else GNbCamOn = false;
        UE_LOG(LogTemp, Display, TEXT("PALM_BOARDNEW standcam=%d at=%.1f,%.1f,%.1f pitch=%.1f yaw=%.1f fov=%.1f"), GNbCamOn ? 1 : 0, GNbCamAt.X, GNbCamAt.Y, GNbCamAt.Z,
            GNbCamRot.Pitch, GNbCamRot.Yaw, GNbCamFov);
    }));

// The street does not bear a limp body. The tiles he fell on (FPalmRagdoll::LayFloor) reach some two metres: pushed farther with the car he would sink. More of them, where he comes to.
static void NbPave(UWorld& World, const AActor& Car, const AActor& Shell, const FVector& Hip, const FTransform& Stands)
{
    constexpr double Tile = 45., Deep = 100.;        // small: at a kerb one of them stands over the edge by no more than half of itself
    const FIntPoint Under(FMath::FloorToInt32(Hip.X / Tile), FMath::FloorToInt32(Hip.Y / Tile));
    for (int32 Ix = -3; Ix <= 3; ++Ix)
        for (int32 Iy = -3; Iy <= 3; ++Iy)
        {
            const FIntPoint Cell(Under.X + Ix, Under.Y + Iy);
            if (GNbFalls.Paved.Contains(Cell)) continue;
            GNbFalls.Paved.Add(Cell);
            const FVector2D Off((Cell.X + .5) * Tile - Stands.GetLocation().X, (Cell.Y + .5) * Tile - Stands.GetLocation().Y);
            const FVector Tilt = Stands.GetRotation().GetUpVector(), At((Cell.X + .5) * Tile, (Cell.Y + .5) * Tile, Stands.GetLocation().Z - (Off.X * Tilt.X + Off.Y * Tilt.Y) / FMath::Max(Tilt.Z, .5));
            if (FMath::Max(FMath::Abs(At.X - GNbFalls.Laid.X), FMath::Abs(At.Y - GNbFalls.Laid.Y)) < 142.) continue;        // the first ones reach at least 165 from where he was
            FCollisionQueryParams Params(SCENE_QUERY_STAT(PalmBoardPave), false, &Car);
            FHitResult Ground;
            if (!World.LineTraceSingleByObjectType(Ground, At + FVector(0., 0., 60.), At - FVector(0., 0., 250.), FCollisionObjectQueryParams(ECC_WorldStatic), Params)) continue;
            if (Ground.bStartPenetrating) { Ground.ImpactPoint = At; Ground.ImpactNormal = FVector::UpVector; }        // in a wall: as high as the car stands, not up there
            AActor* Street = GNbFalls.Street.Get();
            if (!Street)
            {
                FActorSpawnParameters Spawn;
                Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
                Spawn.ObjectFlags |= RF_Transient;
                Street = World.SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Spawn);
                if (!Street) return;
                Street->SetLifeSpan(FMath::Max(Shell.GetLifeSpan(), 1.f));        // as long as what bears him in the car
                GNbFalls.Street = Street;
            }
            UBoxComponent* const Box = NewObject<UBoxComponent>(Street);
            Box->SetMobility(EComponentMobility::Static);
            Box->SetBoxExtent(FVector(Tile * .5 + .5, Tile * .5 + .5, Deep));
            Box->SetCollisionObjectType(ECC_WorldStatic);
            Box->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
            Box->SetCollisionResponseToAllChannels(ECR_Ignore);
            Box->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
            Box->SetGenerateOverlapEvents(false);
            Box->SetCanEverAffectNavigation(false);
            if (!Street->GetRootComponent()) Street->SetRootComponent(Box);
            // Flush with a slope, and not with the side of a stone.
            const FVector Up = Ground.ImpactNormal.Z > .9 ? Ground.ImpactNormal : FVector::UpVector;
            Box->SetWorldLocationAndRotation(Ground.ImpactPoint - Up * Deep, FQuat::FindBetweenNormals(FVector::UpVector, Up));
            Box->RegisterComponent();
        }
}

void FPalmBoardNewB::WorldTick(UWorld* World, ELevelTick Type, float DeltaSeconds)
{
    if (GNbTail.Car.IsValid() && World && GNbTail.Car->GetWorld() == World)
    {

        APalmVehicle& Car = *GNbTail.Car;
        GNbTail.T += FMath::Max(0.f, DeltaSeconds);
        const float U = FMath::Min(GNbTail.T / NbTailSeconds, 1.f);
        if (Car.BoardingPhase != APalmVehicle::EBoardingPhase::None || !Car.Rider) GNbTail = FNbTail();
        else
        {
            Tail(Car, U);
            if (U >= 1.f) GNbTail = FNbTail();
        }
    }
    if (AGulfCharacter* const Limp = GNbFalls.Lies.Get(); Limp && World && Limp->GetWorld() == World && Limp->IsDead() && Limp->GetMesh()->IsSimulatingPhysics())
    {
        // How far his hip went from one picture to the next, and how deep.
        const FVector Hip = Limp->GetMesh()->GetSocketLocation(TEXT("pelvis"));
        GNbFalls.Lain += DeltaSeconds;
        if (const double Went = FVector::Dist(Hip, GNbFalls.Hip); Went > GNbFalls.Most) { GNbFalls.Most = Went; GNbFalls.When = GNbFalls.Lain; GNbFalls.Long = DeltaSeconds; }
        if (const APalmVehicle* const Bears = GNbFalls.Car.Get(); Bears && Bears->ModelRoot)
        {
            // Pushed by another car he may go along with this one or stay on the road. What he does beyond both of them is a throw.
            const FTransform Rides = Bears->ModelRoot->GetComponentTransform();
            GNbFalls.Flung = FMath::Max(GNbFalls.Flung, FMath::Min(FVector::Dist(Hip, GNbFalls.Hip), FVector::Dist(Hip, Rides.TransformPosition(GNbFalls.Rode.InverseTransformPosition(GNbFalls.Hip)))) / FMath::Max(DeltaSeconds, .001f));
            GNbFalls.Rode = Rides;
        }
        // How high the ends of him and his hip are over the street that is under each of them.
        FCollisionQueryParams Params(SCENE_QUERY_STAT(PalmBoardDeep), false, Limp);
        if (GNbFalls.Car.IsValid()) Params.AddIgnoredActor(GNbFalls.Car.Get());
        for (const TCHAR* const Bone : {TEXT("hand_l"), TEXT("hand_r"), TEXT("foot_l"), TEXT("foot_r"), TEXT("head"), TEXT("pelvis")})
        {
            const FVector At = Limp->GetMesh()->GetSocketLocation(Bone);
            FHitResult Ground;
            // Deep under the street, or in a wall, there is no street to be found from here: then it is as high as the car stands.
            const bool bStreet = World->LineTraceSingleByObjectType(Ground, At + FVector(0., 0., 60.), At - FVector(0., 0., 400.), FCollisionObjectQueryParams(ECC_WorldStatic), Params) && !Ground.bStartPenetrating;
            const FVector Off = At - GNbFalls.Rode.GetLocation(), Up = GNbFalls.Rode.GetRotation().GetUpVector();
            GNbFalls.Over = bStreet ? At.Z - Ground.ImpactPoint.Z : Off.Z + (Off.X * Up.X + Off.Y * Up.Y) / FMath::Max(Up.Z, .5);        // the hip is the last of them
            GNbFalls.Deep = FMath::Min(GNbFalls.Deep, GNbFalls.Over);
        }
        GNbFalls.Low = FMath::Min(GNbFalls.Low, Hip.Z);
        GNbFalls.Hip = Hip;
    }
    if (AActor* const Shell = GNbFalls.Shell.Get(); Shell && World && Shell->GetWorld() == World)
    {
        // Another car may push this one while he lies in it: what bears him goes along. Without the car there is nothing to lie on.
        const APalmVehicle* const Car = GNbFalls.Car.Get();
        const FTransform Goal = Car && Car->ModelRoot ? Car->ModelRoot->GetComponentTransform() : GNbFalls.Stood;
        if (!Car || Car->IsHidden() || FVector::DistSquared(Goal.GetLocation(), GNbFalls.Stood.GetLocation()) > FMath::Square(300.)) Shell->Destroy();
        else if (!Goal.Equals(GNbFalls.Stood, .01))
        {
            // A little behind the car: struck by all of its walls within one picture he would be thrown.
            FTransform Now = GNbFalls.Stood;
            Now.BlendWith(Goal, 1.f - FMath::Exp(-DeltaSeconds / .05f));
            TInlineComponentArray<UBoxComponent*> Boxes(Shell);
            for (UBoxComponent* const Box : Boxes)
            {
                const FTransform There = Box->GetComponentTransform().GetRelativeTransform(GNbFalls.Stood) * Now;
                Box->SetWorldLocationAndRotation(There.GetLocation(), There.GetRotation());
            }
            const FVector Ahead = GNbFalls.Hip + Goal.GetLocation() - GNbFalls.Stood.GetLocation();
            GNbFalls.Stood = Now;
            if (GNbFalls.Lies.IsValid()) NbPave(*World, *Car, *Shell, Ahead, Goal);
        }
    }
    if (GNbFalls.Lies.IsValid() && !GNbFalls.Lies->IsDead())
    {
        UE_LOG(LogTemp, Display, TEXT("PALM_BOARDLAY most_cm=%.1f at_s=%.2f frame_ms=%.0f low_z=%.1f last=%.1f,%.1f,%.1f s=%.2f"), GNbFalls.Most, GNbFalls.When, GNbFalls.Long * 1000.f, GNbFalls.Low, GNbFalls.Hip.X, GNbFalls.Hip.Y, GNbFalls.Hip.Z, GNbFalls.Lain);
        const FVector Seat = GNbFalls.Rode.InverseTransformPosition(GNbFalls.Hip);
        UE_LOG(LogTemp, Display, TEXT("PALM_BOARDRODE car_cm=%.1f flung_cms=%.0f deep_cm=%.1f over_cm=%.1f tilt=%.1f in_car=%.0f,%.0f,%.0f"), FVector::Dist(GNbFalls.Rode.GetLocation(), GNbFalls.First.GetLocation()), GNbFalls.Flung, GNbFalls.Deep, GNbFalls.Over,
            FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(GNbFalls.First.GetRotation().GetUpVector().Z, -1., 1.))), Seat.X, Seat.Y, Seat.Z);
        GNbFalls.Lies.Reset();
        if (AActor* const Shell = GNbFalls.Shell.Get()) Shell->Destroy();
        if (AActor* const Street = GNbFalls.Street.Get()) Street->Destroy();
        GNbFalls.Paved.Reset();
    }
    if (GNbFalls.Car.IsValid() && World && GNbFalls.Car->GetWorld() == World && !GNbFalls.Lies.IsValid())
    {
        APalmVehicle& Car = *GNbFalls.Car;
        const bool bLift = Car.ModelId == TEXT("Calima");
        const auto Tell = [&Car](float Dt)          // with palm.BoardWalk.Trace 1, one line a picture: where the panel hangs, as PALM_LIFT has it
        {
            static const IConsoleVariable* const Trace = IConsoleManager::Get().FindConsoleVariable(TEXT("palm.BoardWalk.Trace"));
            const UStaticMeshComponent* const Panel = DoorAt(Car, GNbFalls.Side);
            if (!Trace || Trace->GetInt() == 0 || !Panel) return;
            const FVector Pin = Panel->GetRelativeLocation();
            const FQuat Spin = Panel->GetRelativeRotation().Quaternion();
            UE_LOG(LogTemp, Display, TEXT("PALM_LIFTSHUTS side=%.0f dt=%.4f open=%.4f base=%.3f,%.3f,%.3f rot=%.6f,%.6f,%.6f,%.6f"), GNbFalls.Side, Dt, GNbFalls.Set, Pin.X, Pin.Y, Pin.Z, Spin.X, Spin.Y, Spin.Z, Spin.W);
        };
        if (bLift && GNbFalls.T <= 0.f)
        {
            // Where on the way in it would stand like this, and shutting.
            Tell(0.f);
            float Open = Car.ApproachFraction + .5f * (1.f - Car.ApproachFraction), Shut = 1.f;
            for (int32 Halves = 0; Halves < 20; ++Halves) { const float Mid = (Open + Shut) * .5f; (Car.BoardingDoorFraction(Mid) >= GNbFalls.From ? Open : Shut) = Mid; }
            GNbFalls.T = Open;
        }
        // The coupe's panel is not let drop. It is driven home as it is behind him, and a long picture does not take it further than a short one.
        GNbFalls.T += bLift ? FMath::Clamp(DeltaSeconds, 0.f, .035f) / Car.BoardingDuration : FMath::Max(0.f, DeltaSeconds);
        const float U = bLift ? (GNbFalls.T >= 1.f ? 1.f : 0.f) : FMath::Min(GNbFalls.T / .5f, 1.f);
        const UStaticMeshComponent* const Door = DoorAt(Car, GNbFalls.Side);
        if (Car.IsBoarding() || !Door || FMath::Abs(NbAjar(*Door) - GNbFalls.Set) > .01f) GNbFalls = FNbFalls();        // somebody else has hold of it
        else
        {
            GNbFalls.Set = bLift ? FMath::Min(GNbFalls.Set, Car.BoardingDoorFraction(FMath::Min(GNbFalls.T, 1.f))) : GNbFalls.From * (1.f - U * U);
            Car.SetDoorOpening(GNbFalls.Side, GNbFalls.Set);
            if (bLift) Tell(DeltaSeconds);
            if (U >= 1.f)
            {
                if (GNbFalls.From >= (bLift ? .01f : .02f)) Car.PlayCue(TEXT("car_door_close"));
                GNbFalls = FNbFalls();
            }
        }
    }
    if ((!GNbCamOn && GPalmBoardNew != 2) || !World || !World->IsGameWorld()) return;
    APlayerController* PC = World->GetFirstPlayerController();
    if (GPalmBoardNew == 2)
    {

        const ACharacter* OnFoot = PC ? Cast<ACharacter>(PC->GetPawn()) : nullptr;
        GNbSpeed[1] = GNbSpeed[0];
        GNbSpeed[0] = OnFoot ? float(OnFoot->GetVelocity().Size2D()) : 0.f;
    }
    if (!GNbCamOn) return;
    if (!PC || !PC->PlayerCameraManager) return;
    FMinimalViewInfo View = PC->PlayerCameraManager->GetCameraCacheView();
    View.Location = GNbCamAt;
    View.Rotation = GNbCamRot;
    View.FOV = GNbCamFov;
    PC->PlayerCameraManager->SetCameraCachePOV(View);
}

int32 FPalmBoardNewB::Mode() { return GPalmBoardNew; }

bool FPalmBoardNewB::StepsOverKerb() { return GPalmBoardKerb != 0; }
bool FPalmBoardNewB::TriesBothDoors() { return GPalmBoardTouch != 0; }

// How far the picture was ahead of the car he was placed by, at the worst, from the moment his way was laid out. Whatever it was, he jumped by it.
static TWeakObjectPtr<const APalmVehicle> GNbOwesCar;
static float GNbOwes = 0.f;
static void NbOwes(const APalmVehicle& Car, bool bAnew)
{
    if (bAnew || GNbOwesCar.Get() != &Car) { GNbOwesCar = &Car; GNbOwes = 0.f; }
    const FVector At = Car.GetActorLocation();
    GNbOwes = FMath::Max(GNbOwes, float(FVector::Dist(UPalmCrashFx::Owed(Car).TransformPosition(At), At)));
}

bool FPalmBoardNewB::Eligible(const APalmVehicle& Car, const ACharacter* Who, float Side)
{
    return Knows(Car, Who, Side, false);
}

bool FPalmBoardNewB::Knows(const APalmVehicle& Car, const ACharacter* Who, float Side, bool bOut)
{
    if (GPalmBoardNew != 2 || !Who || Side == 0.f || (Side > 0.f && (!FPalmDoorSide::On() || GPalmBoardBodies == 0))) return false;
    const FNbBody* Body = NbBodyOf(Car.PackRow);
    if (Car.Kind != EPalmVehicleKind::Car || !Body) return false;
    if (GPalmBoardBodies == 0 && (Car.ModelId != TEXT("Ronin") || Body != &NbBodies[0])) return false;
    if (!DoorAt(Car, Side) || !DoorAt(Car, Side)->GetStaticMesh() || !Car.ModelRoot) return false;
    const FPalmSeatRow* Seat = PalmVehicleCabin::FindPackSeat(Car.ModelId);
    if (!Seat || Seat->Pelvis.Y >= 0.) return false;
    const AGulfCharacter* Hero = Cast<AGulfCharacter>(Who);
    if (!Hero || (!bOut && !Hero->IsPlayerControlled())) return false;         // at the wheel it is the car that has the controller
    const USkeletalMeshComponent* Figure = NbOutfit(Who);
    if (!Figure || !Figure->GetSkeletalMeshAsset() || Figure->GetSkeletalMeshAsset()->GetPathName().Contains(TEXT("/Female/"))) return false;
    UWorld* World = Car.GetWorld();
    if (!World) return false;
    if (GPalmBoardBodies == 0)
    {
        if (!World->GetMapName().Contains(TEXT("CityBeachStrip"))) return false;
        for (TActorIterator<APalmVehicle> It(World); It; ++It)
            if (It->ModelId == TEXT("Ronin")) { if (*It != &Car) return false; break; }
    }
    return Car.ModelRoot->GetUpVector().Z >= (NbTilts() ? NbTiltMost : .9986f);
}

const UStaticMeshComponent* FPalmBoardNewB::DoorAt(const APalmVehicle& Car, float Side) { return Side > 0.f ? Car.RightDoor : Car.LeftDoor; }

FTransform FPalmBoardNewB::LeafNow(const APalmVehicle& Car)
{
    const FTransform Leaf = DoorAt(Car, Car.DoorSide)->GetRelativeTransform();
    return Car.DoorSide > 0.f ? FPalmDoorSide::Leaf(Leaf) : Leaf;
}

bool FPalmBoardNewB::OwnsDoor(const APalmVehicle& Car, const ACharacter* Character)
{
    if (GPalmBoardNew != 2) return false;
    if (!Eligible(Car, Character, Car.WalkSide)) return false;
    GNb = FNbState();
    GNb.Car = const_cast<APalmVehicle*>(&Car);
    GNb.bArmed = true;
    return true;
}

bool FPalmBoardNewB::Pose(APalmVehicle& Car, float IntoSeat)
{
    NbOwes(Car, false);
    if (GPalmBoardNew == 0 && GPalmBoardNewTrace == 0 && !GNb.Car.IsValid()) return false;
    const bool bEnter = Car.BoardingPhase == APalmVehicle::EBoardingPhase::Enter;
    if (GNb.bOut)
    {
        if (GNb.Car.Get() == &Car && Car.Rider && GNb.bPlanned && !bEnter)
        {
            const float Keys = NbOutLast + (GNb.Duration + (GNb.bRight ? 0.f : NbTailSeconds) - NbOutLast) / NbOutPace, Left = FMath::Clamp(IntoSeat, 0.f, 1.f) * (Keys + (GNb.bRight ? NbSlideOutSeconds : 0.f));
            const float T = Left <= NbOutLast ? Left : NbOutLast + (Left - NbOutLast) * NbOutPace;
            if (T < GNb.Duration - 2.e-4f) Apply(Car, T);
            else if (GNb.bRight) Slide(Car, (Left - Keys) / NbSlideOutSeconds);
            else
            {
                Car.SetDoorOpening(Car.DoorSide, 0.f);
                Car.Rider->SetRelativeTransform(Car.BoardingSeat);
                NbLetsGo(GNb, Car.LeftDoor->GetRelativeTransform());
                Tail(Car, FMath::Clamp((T - GNb.Duration) / NbTailSeconds, 0.f, 1.f));
            }
            if (GNb.bRight && !Car.bPlayedDoorOpen && T < GNb.Duration && GNb.Door.At(T) > 1.f)
            {
                Car.bPlayedDoorOpen = true;
                Car.PlayCue(TEXT("car_door_open"), .65f);
            }
            if (!GNb.bShut && T < 1.f && GNb.Door.At(T) < .5f)
            {
                GNb.bShut = true;
                Car.PlayCue(TEXT("car_door_close"));
            }
            Fit(Car, true);
            return true;
        }
        GNb = FNbState();
    }
    if (!bEnter || !Car.Rider)
    {
        if (Car.BoardingPhase == APalmVehicle::EBoardingPhase::Exit) Fit(Car, false);
        if (GNb.Car.Get() == &Car) GNb = FNbState();
        return false;
    }
    const float T = Car.BoardingTime;
    const bool bMine = GNb.Car.Get() == &Car;
    if (!(bMine && GNb.bPlanned && T >= GNb.LastT - 1.e-4f))
    {

        bool bTake = false;
        if (!(GNb.Refused.Get() == &Car && T >= GNb.RefusedT - 1.e-4f))
        {
            const bool bArmed = bMine && GNb.bArmed;
            if (Eligible(Car, Car.Driver, Car.DoorSide))
            {
                GNb = FNbState();
                GNb.Car = &Car;
                GNb.bArmed = bArmed;
                bTake = Plan(Car);
            }
        }
        if (!bTake)
        {
            if (GNb.Car.Get() == &Car) GNb = FNbState();
            GNb.Refused = &Car;
            GNb.RefusedT = T;
            Fit(Car, false);
            if (GPalmBoardNewTrace != 0 && Car.ModelId == TEXT("Ronin") && Car.DoorSide < 0.f)
            {

                const float Was = (GNbOldCar.Get() == &Car && T >= GNbOldT) ? GNbOldT : 0.f;
                Measure(Car, Was, TEXT("old"));
                GNbOldCar = &Car;
                GNbOldT = T;
            }
            return false;
        }
    }
    GNb.LastT = T;
    if (GNb.bRight && !Car.bPlayedDoorOpen && T < GNb.Duration && GNb.Door.At(T) > 1.f)
    {
        Car.bPlayedDoorOpen = true;
        Car.PlayCue(TEXT("car_door_open"), .65f);
    }
    if (!GNb.bRight || T < GNb.Duration - 1.e-4f) Apply(Car, T);
    else
    {
        if (!GNb.bShut)
        {
            GNb.bShut = true;
            GNbHeard = &Car;
            Car.PlayCue(TEXT("car_door_close"));
        }
        Slide(Car, (T - GNb.Duration) / NbSlideSeconds);
    }
    Fit(Car, true);
    if (GPalmBoardNewTrace != 0 && !GNb.bRight) Measure(Car, FMath::Min(T, GNb.Duration), TEXT("new"));
    if (IntoSeat >= 1.f) GNb = FNbState();         // on the frame that seats him and no sooner, or the next one would plan all of it anew
    return true;
}

bool FPalmBoardNewB::ShutIn(const APalmVehicle& Car)
{
    if (GNbOwes > .5f) UE_LOG(LogTemp, Display, TEXT("PALM_BOARD_OWED id=%s out=0 cm=%.1f"), *Car.ModelId, GNbOwes);
    const bool bHeard = GNbHeard.Get() == &Car;
    GNbHeard.Reset();
    return bHeard;
}

bool FPalmBoardNewB::HearsDoor(const APalmVehicle& Car) { return GNb.bPlanned && GNb.bRight && GNb.Car.Get() == &Car; }

bool FPalmBoardNewB::BreaksOff(APalmVehicle& Car, bool bDead, FTransform& OutPlace, bool& bOutPlaced)
{
    bOutPlaced = false;
    if (GPalmBoardBreak == 0) return false;
    const UStaticMeshComponent* const Door = DoorAt(Car, Car.DoorSide);
    const float Open = Door ? NbAjar(*Door) : 0.f;
    if (bDead && Car.Rider && Car.Driver && Car.Rider->GetBoneIndex(TEXT("pelvis")) != INDEX_NONE)
    {
        // Beside the car, level with his hip, and up on the kerb if that is what is under him.
        const FTransform Model = Car.ModelRoot->GetComponentTransform();
        const FVector Hip = Model.InverseTransformPosition(Car.Rider->GetBoneLocationByName(TEXT("pelvis"), EBoneSpaces::WorldSpace));
        const UCapsuleComponent* const Capsule = Car.Driver->GetCapsuleComponent();
        const double Radius = Capsule->GetScaledCapsuleRadius(), Out = FMath::Max(Hip.Y * Car.DoorSide, Car.Dimensions.Y * .5 + Radius + 6.);
        for (int32 I = 0; !bOutPlaced && I < 4; ++I)
        {
            const FVector Point = Model.TransformPosition(FVector(Hip.X, (Out + 14. * I) * Car.DoorSide, 0.));
            double High = -1.e9;
            for (int32 Way = 0; Way < 5; ++Way)
            {
                FHitResult Floor;
                const FVector Off = Way == 0 ? FVector::ZeroVector : FVector(Way < 3 ? Radius : 0., Way < 3 ? 0. : Radius, 0.) * (Way % 2 == 0 ? 1. : -1.);
                if (Car.Surface(Point + Off, Floor) && Floor.ImpactNormal.Z >= .65f && FMath::Abs(Floor.ImpactPoint.Z - Point.Z) < 40.) High = FMath::Max(High, double(Floor.ImpactPoint.Z));
            }
            const FVector At(Point.X, Point.Y, High + Capsule->GetScaledCapsuleHalfHeight() + 3.);
            if (High < -1.e8 || !Car.DoorIsClear(Car.Driver, At)) continue;
            OutPlace = FTransform(FRotator(0., Car.Rider->GetComponentRotation().Yaw + 90., 0.), At);
            bOutPlaced = true;
        }
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_BOARDBREAK id=%s side=%s dead=%d door=%.0f by_the_door=%d t=%.2f"), *Car.ModelId, Car.DoorSide > 0.f ? TEXT("R") : TEXT("L"), bDead ? 1 : 0, Open * 66.f, bOutPlaced ? 1 : 0, Car.BoardingTime);
    if (GNb.Car.Get() == &Car) GNb = FNbState();
    if (GNbTail.Car.Get() == &Car) GNbTail = FNbTail();
    if (Open < (Car.ModelId == TEXT("Calima") ? .001f : .02f)) return false;       // its rear edge is 6 cm out at .02
    GNbFalls.Car = &Car;
    GNbFalls.Side = Car.DoorSide;
    GNbFalls.From = GNbFalls.Set = Open;
    GNbFalls.T = 0.f;
    return true;
}

bool FPalmBoardNewB::Holds(const APalmVehicle& Car, TMap<FName, FTransform>& OutBones, FTransform& OutPlace)
{
    UPoseableMeshComponent* const Rider = Car.Rider;
    if (GPalmBoardBreak == 0 || !PalmStagger::IsOn() || !Rider || !Rider->GetSkinnedAsset() || !Car.Driver || !Car.ModelRoot || Rider->GetBoneIndex(TEXT("pelvis")) == INDEX_NONE) return false;
    for (int32 I = 0; I < Rider->GetNumBones(); ++I) OutBones.Add(Rider->GetBoneName(I), Rider->GetBoneTransformByName(Rider->GetBoneName(I), EBoneSpaces::WorldSpace));
    const FVector Hip = OutBones.FindChecked(TEXT("pelvis")).GetLocation();
    const FTransform Model = Car.ModelRoot->GetComponentTransform();
    FVector Under = Model.InverseTransformPosition(Hip);
    Under = Model.TransformPosition(FVector(Under.X, Under.Y, 0.));
    FHitResult Floor;
    if (Car.Surface(Under, Floor) && FMath::Abs(Floor.ImpactPoint.Z - Under.Z) < 75.) Under.Z = Floor.ImpactPoint.Z;
    OutPlace = FTransform(FRotator(0., Rider->GetComponentRotation().Yaw + 90., 0.), FVector(Hip.X, Hip.Y, Under.Z + Car.Driver->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 3.));
    return true;
}

void FPalmBoardNewB::Lends(ACharacter& Who, const TMap<FName, FTransform>& Had)
{
    USkeletalMeshComponent* const Leader = Who.GetMesh();
    if (!Leader || !Leader->GetSkeletalMeshAsset()) return;
    const FReferenceSkeleton& Bones = Leader->GetSkeletalMeshAsset()->GetRefSkeleton();
    TArray<FTransform>& Space = const_cast<TArray<FTransform>&>(Leader->GetComponentSpaceTransforms());
    if (Space.Num() != Bones.GetNum()) return;
    const TArray<FTransform> Plain = Leader->GetBoneSpaceTransforms();
    const FTransform Here = Leader->GetComponentTransform();
    for (int32 I = 0; I < Bones.GetNum(); ++I)
    {
        const int32 Parent = Bones.GetParentIndex(I);
        const FTransform* const Bone = Had.Find(Bones.GetBoneName(I));
        if (Parent == INDEX_NONE) Space[I] = Bones.GetRefBonePose()[I];
        else if (Bone) Space[I] = Bone->GetRelativeTransform(Here);
        else Space[I] = (Plain.IsValidIndex(I) ? Plain[I] : Bones.GetRefBonePose()[I]) * Space[Parent];
        Space[I].NormalizeRotation();
    }
}

void FPalmBoardNewB::Waits(APalmVehicle& Car, ACharacter& Who, AActor* Shell, const FVector& Was)
{
    if (AActor* const Old = GNbFalls.Shell.Get()) Old->Destroy();
    if (AActor* const Old = GNbFalls.Street.Get()) Old->Destroy();
    GNbFalls.Paved.Reset();
    const UStaticMeshComponent* const Door = DoorAt(Car, Car.DoorSide);
    GNbFalls.Car = &Car;
    GNbFalls.Side = Car.DoorSide;
    GNbFalls.From = GNbFalls.Set = Door ? NbAjar(*Door) : 0.f;
    GNbFalls.T = 0.f;
    GNbFalls.Lies = Cast<AGulfCharacter>(&Who);
    GNbFalls.Shell = Shell;
    GNbFalls.Stood = GNbFalls.First = GNbFalls.Rode = Car.ModelRoot->GetComponentTransform();
    GNbFalls.Flung = 0.;
    const FVector Hip = Who.GetMesh()->GetSocketLocation(TEXT("pelvis"));
    GNbFalls.Hip = Was;
    GNbFalls.Laid = Who.GetActorLocation();
    GNbFalls.Low = Hip.Z;
    GNbFalls.Deep = 1.e4;
    GNbFalls.Over = 0.;
    GNbFalls.Most = 0.;
    GNbFalls.Lain = GNbFalls.When = GNbFalls.Long = 0.f;
    UE_LOG(LogTemp, Display, TEXT("PALM_BOARDLIES id=%s side=%s door=%.0f was=%.1f,%.1f,%.1f hip=%.1f,%.1f,%.1f shift_cm=%.1f ground=%.1f"), *Car.ModelId, Car.DoorSide > 0.f ? TEXT("R") : TEXT("L"), GNbFalls.From * 66.f,
        Was.X, Was.Y, Was.Z, Hip.X, Hip.Y, Hip.Z, FVector::Dist(Was, Hip), Who.GetActorLocation().Z - Who.GetSimpleCollisionHalfHeight() - 3.);
}

// Something is there that does not step aside when it is asked to.
static bool NbWalled(const APalmVehicle& Car, const ACharacter& Who, const FVector& At, float Slim = 0.f)
{
    const UCapsuleComponent* const Capsule = Who.GetCapsuleComponent();
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmBoardOutWalled), false, &Car);
    Query.AddIgnoredActor(&Who);
    TArray<FOverlapResult> Found;
    Car.GetWorld()->OverlapMultiByChannel(Found, At, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius() - Slim, Capsule->GetScaledCapsuleHalfHeight()), Query);
    return Found.ContainsByPredicate([](const FOverlapResult& Each) { return Each.bBlockingHit && !(Each.GetActor() && Each.GetActor()->IsA<ACharacter>()); });
}

// The edge of a kerb reaches into his capsule. He stands so much higher then, the round end of it on that edge.
static bool NbPerches(const APalmVehicle& Car, const ACharacter& Who, FVector& At)
{
    const UCapsuleComponent* const Capsule = Who.GetCapsuleComponent();
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmBoardOutPerches), false, &Car);
    Query.AddIgnoredActor(&Who);
    FHitResult Edge;
    if (!Car.GetWorld()->SweepSingleByChannel(Edge, At + FVector(0., 0., 26.), At - FVector(0., 0., 6.), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius(), Capsule->GetScaledCapsuleHalfHeight()), Query)
        || Edge.bStartPenetrating || Edge.ImpactNormal.Z < .65) return false;
    At.Z = Edge.Location.Z + 2.15;
    return true;
}

bool FPalmBoardNewB::BeginOut(APalmVehicle& Car)
{
    GNb = FNbState();
    // He has braked to a stop a moment ago and the body still nods on its springs: all this is measured with the car as it will stand, if the street under its wheels is level.
    struct FStill
    {
        USceneComponent* Body = nullptr;
        FQuat Hung = FQuat::Identity;
        ~FStill() { if (Body) Body->SetRelativeRotation(Hung); }
    } Still;
    const double Up = Car.ModelRoot ? double(Car.ModelRoot->GetUpVector().Z) : 1.;
    if (GPalmBoardTouch != 0 && Up < .9986 && Up > .985 && Car.RoadWheels.Num() == 4)
    {
        double Low = MAX_dbl, High = -MAX_dbl;
        for (const auto& Wheel : Car.RoadWheels)
        {
            Low = FMath::Min(Low, Wheel.SupportNormal.Z > .9 ? double(Wheel.SupportPoint.Z) : -MAX_dbl);
            High = FMath::Max(High, double(Wheel.SupportPoint.Z));
        }
        if (High - Low < 6.)
        {
            Still.Hung = Car.ModelRoot->GetRelativeTransform().GetRotation();
            Still.Body = Car.ModelRoot;
            Car.ModelRoot->SetRelativeRotation(Car.GetActorTransform().GetRotation().Inverse() * FRotator(0., Car.GetActorRotation().Yaw, 0.).Quaternion());
        }
    }
    const auto Not = [&Car, Up](const TCHAR* Why)
    {
        UE_LOG(LogTemp, Display, TEXT("PALM_BOARD_OUT id=%s take=0 why=%s tilt_deg=%.1f"), *Car.ModelId, Why, NbLeans(Up));
        return false;
    };
    if (GPalmBoardOut == 0) return false;
    if (!Knows(Car, Car.Driver, Car.DoorSide, true)) return Up < .9986 && GPalmBoardNew == 2 ? Not(TEXT("tilt")) : false;
    const FNbBody* Body = NbBodyOf(Car.PackRow);
    UPoseableMeshComponent* Rider = Car.Rider;
    const USkeletalMesh* Mesh = Rider ? Cast<USkeletalMesh>(Rider->GetSkinnedAsset()) : nullptr;
    const int32 Bones = Car.StandingBones.Num();
    if (!Body || !Mesh || Bones == 0 || Car.SeatedBones.Num() != Bones || Rider->BoneSpaceTransforms.Num() != Bones) return false;

    // He ends behind the rear edge of the leaf, as far from the body as the old place at the door.
    const FTransform Model = Car.ModelRoot->GetComponentTransform();
    const UStaticMeshComponent* Door = DoorAt(Car, Car.DoorSide);
    const FBox Box = Door->GetStaticMesh()->GetBoundingBox();
    const FVector2D Edge = NbEdge(*Body, LeafNow(Car).GetLocation(), Car.DoorSide > 0.f ? FPalmDoorSide::Leaf(Box) : Box);
    const FVector Over(1., Car.DoorSide > 0.f ? -1. : 1., 1.);
    FNbStreet Street;
    if (NbTilts()) Street.Set(Over * Model.InverseTransformVectorNoScale(FVector::UpVector));
    FVector Old = Over * Model.InverseTransformPosition(Car.ExitCapsule);
    if (Street.bOn) Old -= Street.Up * (Old.Z / Street.Up.Z);
    const auto Spot = [&Model, &Over, &Street](double X, double Y) { return Model.TransformPosition(Over * Street.Put(FVector(X, Y, 0.))); };
    // The box his own car drives with, which no query looks at. A slanting crash draws the body up to half a metre to one side of it.
    const auto InBox = [&Car](const FVector& At)
    {
        const FVector In = Car.Hull->GetComponentTransform().InverseTransformPosition(At), Box = Car.Hull->GetScaledBoxExtent();
        const double Room = Car.Driver->GetCapsuleComponent()->GetScaledCapsuleRadius() + 1.99;
        return FMath::Abs(In.Y) < Box.Y + Room && FMath::Abs(In.X) < Box.X + Room;
    };
    FVector Place = Spot(NbStance.X + Edge.X, Old.Y);
    const float Half = Car.Driver->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    bool bPlace = false, bAmong = false, bClose = false;
    int32 NoFloor = 0, Uneven = 0, Barred = 0;
    // The top of a low post or block is no place to end on: next to nothing a foot away is as high as it. A kerb is, on its own side.
    const auto OnPost = [&Car](const FHitResult& Top)
    {
        int32 Same = 0;
        for (int32 K = 0; K < 8; ++K)
        {
            const double X = 30. * FMath::Cos(K * UE_DOUBLE_PI / 4.), Y = 30. * FMath::Sin(K * UE_DOUBLE_PI / 4.);
            FHitResult Near;
            Same += Car.Surface(Top.ImpactPoint + FVector(X, Y, 0.), Near) && Near.ImpactNormal.Z >= .65f
                && FMath::Abs(Near.ImpactPoint.Z - Top.ImpactPoint.Z + (Near.ImpactNormal.X * X + Near.ImpactNormal.Y * Y) / Near.ImpactNormal.Z) < 5.;
        }
        return Same < 2;
    };
    const int32 Tries = GPalmBoardKerb != 0 ? 11 : 1;       // further out by 6 cm each, and at last where he is without a look at the kerb
    for (int32 Turn = 0; !bPlace && Turn < (GPalmBoardTouch != 0 ? 2 : 1) * Tries; ++Turn)      // the second time round somebody may stand there: he is asked aside meanwhile
    {
        const int32 I = Turn % Tries;
        FVector Try = Spot(NbStance.X + Edge.X, Old.Y - (I < 10 ? 6. * I : 0.));
        FHitResult Floor, Beside;
        if (!Car.Surface(Try, Floor) || Floor.ImpactNormal.Z < .65f || FMath::Abs(Floor.ImpactPoint.Z - Try.Z) > (GPalmBoardKerb != 0 ? 32.f : 20.f)) { ++NoFloor; continue; }
        bool bLevel = true;         // not with one foot on the kerb and the other beside it
        if (GPalmBoardKerb != 0 && I < 10)
            for (const float Foot : {-18.f, 18.f})
            {
                const FVector Aside = Spot(NbStance.X + Edge.X, Old.Y - 6. * I - Foot);
                const double Slopes = Street.bOn ? FVector2D::DotProduct(FVector2D(Aside - Try), FVector2D(Floor.ImpactNormal)) / Floor.ImpactNormal.Z : 0.;
                bLevel &= Car.Surface(Aside, Beside) && FMath::Abs(Beside.ImpactPoint.Z - Floor.ImpactPoint.Z + Slopes) < 4.f;
            }
        if (!bLevel) { ++Uneven; continue; }
        Try.Z = Floor.ImpactPoint.Z + Half + 4.f;
        const auto Free = [&] { return !InBox(Try) && (Turn < Tries ? Car.DoorIsClear(Car.Driver, Try) : !NbWalled(Car, *Car.Driver, Try)); };
        if (!Free() && !(Street.bOn && NbPerches(Car, *Car.Driver, Try) && Free())) { ++Barred; continue; }
        if (OnPost(Floor)) { ++Uneven; continue; }
        Place = Try;
        bPlace = true;
        bAmong = Turn >= Tries;
    }
    // Another car has stopped right beside his, often at an angle. If his body has room where he shuts the door, he ends closer to his own car, or a step ahead of that place or behind it.
    const auto Stands = [&Car, Half, &OnPost](FVector& At, float Slim)
    {
        FHitResult Floor;
        if (!Car.Surface(At, Floor) || Floor.ImpactNormal.Z < .65f || FMath::Abs(Floor.ImpactPoint.Z - At.Z) > 32.f) return false;
        At.Z = Floor.ImpactPoint.Z + Half + 4.f;
        return !NbWalled(Car, *Car.Driver, At, Slim) && !OnPost(Floor);
    };
    FVector Stance = Spot(NbStance.X + Edge.X, NbStance.Y + Edge.Y);
    if (!bPlace && GPalmBoardTouch != 0 && Stands(Stance, 12.f))
        for (const float Along : {0.f, 12.f, -12.f, 24.f, -24.f, 36.f, -36.f, 48.f, -48.f, 60.f})
            for (const float Closer : {0.f, 6.f, 11.f, 16.f})
            {
                FVector Try = Spot(NbStance.X + Edge.X + Along, Old.Y + Closer);
                if (bPlace || InBox(Try) || !Stands(Try, 0.f)) continue;
                bAmong = !Car.DoorIsClear(Car.Driver, Try);
                Stance = Try;
                bPlace = bClose = true;
            }
    if (!bPlace || bClose)
        UE_LOG(LogTemp, Display, TEXT("PALM_BOARD_OUT3 id=%s side=%s no_floor=%d uneven=%d barred=%d close=%d"), *Car.ModelId, Car.DoorSide > 0.f ? TEXT("R") : TEXT("L"), NoFloor, Uneven, Barred, bClose ? 1 : 0);
    if (!bPlace) return Not(TEXT("place"));
    if (bClose) Place = Stance;
    if (FHitResult Floor; Street.bOn && Car.Surface(Place - FVector(0., 0., Half + 4.), Floor) && Floor.ImpactNormal.Z > .65)      // as high as he stands when he walks on from there
    {
        Place.Z = Floor.ImpactPoint.Z + Half + 2.15 + Car.Driver->GetCapsuleComponent()->GetScaledCapsuleRadius() * (1. / Floor.ImpactNormal.Z - 1.);
        if (FVector On = Place; NbPerches(Car, *Car.Driver, On) && On.Z > Place.Z + .5) Place.Z = On.Z;
    }

    // Not back into the stride he got in with.
    const TArray<FTransform> Keep = Rider->BoneSpaceTransforms, Stood = Car.StandingBones;
    Rider->BoneSpaceTransforms = Stood;
    const auto P = [Rider](const TCHAR* Name) { return Rider->GetBoneLocationByName(Name, EBoneSpaces::ComponentSpace); };
    const FVector Hip = P(TEXT("pelvis")), Feet[2] = {P(TEXT("foot_l")), P(TEXT("foot_r"))};
    const bool bStood = FMath::Abs(Feet[0].Z - Feet[1].Z) < 4. && FMath::Abs(Feet[0].Y - Feet[1].Y) < 40. && P(TEXT("spine_03")).Y - Hip.Y < 9. && FMath::Max(P(TEXT("hand_l")).Z, P(TEXT("hand_r")).Z) - Hip.Z < 5.;
    if (!bStood) Car.StandingBones = NbUpright(Rider, Mesh->GetRefSkeleton());
    Rider->BoneSpaceTransforms = Keep;

    const FTransform WasStart = Car.BoardingStart;
    const float WasSeconds = Car.BoardingDuration, WasFraction = Car.ApproachFraction;
    Car.BoardingStart = (Car.StandingOnActor * FTransform(FRotator(0, Car.GetActorRotation().Yaw, 0), Place)).GetRelativeTransform(Model);
    GNb.Car = &Car;
    GNb.bOut = true;
    const bool bPlan = Plan(Car) && !GNb.bApproach;
    Car.ApproachFraction = WasFraction;
    if (!bPlan)
    {
        Car.BoardingStart = WasStart;
        Car.BoardingDuration = WasSeconds;
        Car.StandingBones = Stood;
        GNb = FNbState();
        return Not(TEXT("plan"));
    }
    for (int32 Leg = 0; Leg < 2; ++Leg)
        for (int32 I = 0; I < GNb.Foot[Leg].Pieces.Num(); ++I)
        {
            Apply(Car, FMath::Max(0.f, GNb.Foot[Leg].Pieces[I].T0 - .002f));
            GNb.Heels[Leg].Add({GNb.HeelDeg[Leg], GNb.HeelAxis[Leg], GNb.HeelOffset[Leg]});
            Apply(Car, FMath::Min(GNb.Duration, GNb.Foot[Leg].Pieces[I].T1 + .002f));
            GNb.Tips[Leg].Add({GNb.HeelDeg[Leg], GNb.HeelAxis[Leg], GNb.HeelOffset[Leg]});
        }
    if (GPalmBoardLevel != 0 && GNb.bTouch)
    {
        Apply(Car, GNb.Holds[0].On);
        GNb.LetLean = GNb.Lean;
        GNb.LetDown = GNb.Down;
    }
    Car.SetDoorOpening(Car.DoorSide, 0.f);
    Rider->BoneSpaceTransforms = Keep;
    Rider->SetRelativeTransform(Car.BoardingSeat);
    Rider->RefreshBoneTransforms();
    Car.ExitCapsule = Place;
    Car.BoardingDuration = NbOutLast + (GNb.Duration + (GNb.bRight ? 0.f : NbTailSeconds) - NbOutLast) / NbOutPace + (GNb.bRight ? NbSlideOutSeconds : 0.f);
    UE_LOG(LogTemp, Display, TEXT("PALM_BOARD_OUT id=%s body=%s s=%.2f stood=%d place=%.1f,%.1f,%.1f side=%s among=%d close=%d tilt=%.1f"), *Car.ModelId, Body->Key, Car.BoardingDuration, bStood ? 1 : 0, Place.X, Place.Y, Place.Z,
        GNb.bRight ? TEXT("R") : TEXT("L"), bAmong ? 1 : 0, bClose ? 1 : 0, NbLeans(Up));
    return true;
}

// What he was doing when he got in is no stance to get out into: in mid stride, getting up from a landing, with both shoes down on the street while he himself was up on the kerb.
static bool NbIsStance(const FReferenceSkeleton& Ref, const TArray<FTransform>& Bones, double Slack)
{
    const auto At = [&Ref](const TArray<FTransform>& In, const TCHAR* Name) { return NbBoneIn(Ref, In, Name).GetLocation(); };
    const TArray<FTransform>& Rest = Ref.GetRefBonePose();
    const FVector Hip = At(Bones, TEXT("pelvis")), Feet[2] = {At(Bones, TEXT("foot_l")), At(Bones, TEXT("foot_r"))};
    const double Sole = (At(Rest, TEXT("foot_l")).Z + At(Rest, TEXT("foot_r")).Z) * .5;
    return FMath::Abs(Feet[0].Z - Sole) < 2.5 * Slack && FMath::Abs(Feet[1].Z - Sole) < 2.5 * Slack && FMath::Abs(Feet[0].Y - Feet[1].Y) < 40. && FMath::Abs(Hip.Z - At(Rest, TEXT("pelvis")).Z) < 4. * Slack
        && At(Bones, TEXT("spine_03")).Y - Hip.Y < 9. && FMath::Max(At(Bones, TEXT("hand_l")).Z, At(Bones, TEXT("hand_r")).Z) - Hip.Z < 5.;
}

// The clip he stands in when nothing else goes on, chosen as FPalmMotionDriver::Update does.
static UAnimSequence* NbIdleOf(const ACharacter& Who, const USkeletalMeshComponent& Leader, const USkeletalMeshComponent& Shown)
{
    const USkeletalMesh* const Body = Leader.GetSkeletalMeshAsset();
    TMap<FName, TObjectPtr<UAnimSequence>> Clips;
    TMap<FName, float> Speeds;
    GetMutableDefault<UPalmMotionLibrary>()->LoadFamily(Shown.GetSkeletalMeshAsset()->GetPathName().Contains(TEXT("/Female/")) ? TEXT("Female") : TEXT("Male"), UPalmMotionLibrary::ActivePlan(),
        Body ? Body->GetSkeleton() : nullptr, Clips, Speeds);
    const AGulfCharacter* const Hero = Cast<AGulfCharacter>(&Who);
    const int32 Kind = Hero ? Hero->GetPresetIndex() % 3 : 0;
    UAnimSequence* const Own = Kind == 0 ? nullptr : Clips.FindRef(Kind == 1 ? TEXT("Idle2") : TEXT("Idle3")).Get();
    return Own ? Own : Clips.FindRef(TEXT("Idle")).Get();
}

void FPalmBoardNewB::Stands(APalmVehicle& Car)
{
    NbOwes(Car, true);
    ACharacter* const Who = Car.Driver;
    UPoseableMeshComponent* const Rider = Car.Rider;
    const USkeletalMesh* const Mesh = Rider ? Cast<USkeletalMesh>(Rider->GetSkinnedAsset()) : nullptr;
    if (GPalmBoardHandover == 0 || !Who || !Mesh || Mesh->GetRefSkeleton().GetNum() != Car.StandingBones.Num()) return;
    const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
    USkeletalMeshComponent* const Leader = Who->GetMesh();
    const USkeletalMeshComponent* const Shown = NbOutfit(Who);
    TArray<FTransform> Space, Bones = Car.StandingBones;
    double Slack = 1.;
    auto* const Motion = Leader && Shown ? Cast<UPalmMotionAnimInstance>(Leader->GetAnimInstance()) : nullptr;
    if (Motion && Shown->GetSkeletalMeshAsset() == Mesh)
    {
        // His clip stands still until he is seen again, so that he is met in the very stance the figure ends in. Which way he looks is for later.
        const float Looks[] = {Motion->HeadYaw, Motion->HeadPitch, Motion->GazeYaw, Motion->GazePitch};
        Motion->HeadYaw = Motion->HeadPitch = Motion->GazeYaw = Motion->GazePitch = 0.f;
        if (!Motion->bArmed)
            if (UAnimSequence* const Idle = Motion->bStand && Motion->LeadRole.IsNone() && Motion->ActiveSequence ? Motion->ActiveSequence.Get() : NbIdleOf(*Who, *Leader, *Shown))
            {
                Motion->SetMotion(Idle, true, 0.f, false, 0.f, 0.f);
                Slack = 2.;
            }
        Leader->TickAnimation(0.f, false);
        Leader->RefreshBoneTransforms();
        Motion->HeadYaw = Looks[0];
        Motion->HeadPitch = Looks[1];
        Motion->GazeYaw = Looks[2];
        Motion->GazePitch = Looks[3];
        Space.SetNumUninitialized(Bones.Num());
        for (int32 I = 0; I < Bones.Num(); ++I)
        {
            const int32 Parent = Ref.GetParentIndex(I);
            Space[I] = Shown->GetSocketTransform(Ref.GetBoneName(I), RTS_Component);
            Bones[I] = Parent == INDEX_NONE ? Space[I] : Space[I].GetRelativeTransform(Space[Parent]);
        }
    }
    const bool bOwn = NbIsStance(Ref, Bones, Slack);
    if (!bOwn) Bones = NbUpright(Rider, Ref);
    const FVector Was = NbBoneIn(Ref, Car.StandingBones, TEXT("pelvis")).GetLocation(), Now = NbBoneIn(Ref, Bones, TEXT("pelvis")).GetLocation();
    Car.StandingBones = Bones;
    if (Car.HasBoardingLegs())
        for (int32 Leg = 0; Leg < 2; ++Leg)
        {
            const FTransform Ankle = NbBoneIn(Ref, Bones, NbLegNames[Leg][2]);
            Car.StandingFeet[Leg] = Ankle;
            Car.SoleHeight[Leg] = FMath::Clamp(float(Ankle.GetLocation().Z - NbBoneIn(Ref, Bones, Leg == 0 ? TEXT("ball_l") : TEXT("ball_r")).GetLocation().Z) + 3.f, 7.f, 14.f);
        }
    UE_LOG(LogTemp, Display, TEXT("PALM_BOARD_STANCE id=%s own=%d clip=%s hip=%.1f was=%.1f"), *Car.ModelId, bOwn ? 1 : 0, Motion ? *GetNameSafe(Motion->ActiveSequence) : TEXT("-"), Now.Z, Was.Z);
}

// Hip, head, both shoes and both hands in one picture, in the world, which way his hips face, and where he was going.
struct FNbSeen { TWeakObjectPtr<const APalmVehicle> Car; FVector At[6], Goes = FVector::ZeroVector; float Faces = 0.f; };
static FNbSeen GNbSeen;
static FNbSeen NbSees(const USkinnedMeshComponent& Body)
{
    static const FName Names[] = {TEXT("pelvis"), TEXT("head"), TEXT("foot_l"), TEXT("foot_r"), TEXT("hand_l"), TEXT("hand_r")};
    FNbSeen Out;
    for (int32 I = 0; I < 6; ++I) Out.At[I] = Body.GetSocketTransform(Names[I]).GetLocation();
    Out.Faces = float((Body.GetSocketTransform(TEXT("thigh_r")).GetLocation() - Body.GetSocketTransform(TEXT("thigh_l")).GetLocation()).Rotation().Yaw);
    return Out;
}
struct FNbHop
{
    float By[6], Turn;
    FNbHop(const FNbSeen& A, const FNbSeen& B) : Turn(FMath::Abs(FMath::FindDeltaAngleDegrees(A.Faces, B.Faces))) { for (int32 I = 0; I < 6; ++I) By[I] = float(FVector::Dist(A.At[I], B.At[I])); }
    float Most() const { return FMath::Max(FMath::Max(By[0], By[1]), FMath::Max(By[2], By[3])); }
    // The worse of the two, joint by joint.
    void Or(float Least) { for (float& One : By) One = FMath::Max(One, Least); }
    void Or(const FNbHop& Other) { for (int32 I = 0; I < 6; ++I) By[I] = FMath::Max(By[I], Other.By[I]); Turn = FMath::Max(Turn, Other.Turn); }
};
// The same man as the picture has him. A car that hit something is drawn further on than it is while it moves, and whoever hangs on it with it.
static FNbSeen GNbShown;
static FNbSeen NbShown(const APalmVehicle& Car, const FNbSeen& Seen)
{
    const FTransform Owed = UPalmCrashFx::Owed(Car);
    FNbSeen Out = Seen;
    for (FVector& At : Out.At) At = Owed.TransformPosition(At);
    Out.Faces = float(Owed.TransformVectorNoScale(FRotator(0., Seen.Faces, 0.).Vector()).Rotation().Yaw);
    return Out;
}

void FPalmBoardNewB::Drawn(const APalmVehicle& Car, const USkinnedMeshComponent& Body)
{
    GNbSeen = NbSees(Body);
    GNbSeen.Car = &Car;
    if (Body.GetOwner() != &Car) GNbSeen.Goes = Body.GetOwner()->GetVelocity();
    GNbShown = Body.GetOwner() == &Car ? NbShown(Car, GNbSeen) : GNbSeen;
    NbOwes(Car, Body.GetOwner() != &Car);
}

void FPalmBoardNewB::TookOver(const APalmVehicle& Car)
{
    if (GNbSeen.Car.Get() != &Car || !Car.Rider) return;
    const FNbSeen From = GNbSeen;
    GNbSeen = FNbSeen();
    FNbSeen Then = From;         // a step on at the pace he came with; the shoe he stands on stays where it is
    for (FVector& At : Then.At) At += From.Goes * Car.GetWorld()->GetDeltaSeconds();
    Car.Rider->RefreshBoneTransforms();
    const FNbSeen Now = NbSees(*Car.Rider);
    const FNbSeen Shown = NbShown(Car, Now);
    FNbHop Hop(Then, Now), Still(From, Now);
    Hop.Or(FNbHop(Then, Shown));
    Still.Or(FNbHop(From, Shown));
    if (GNbOwes > .5f) { Hop.Or(GNbOwes); Still.Or(GNbOwes); }
    UE_LOG(LogTemp, Display, TEXT("PALM_BOARD_SEAM id=%s out=0 hip=%.1f head=%.1f foot_l=%.1f foot_r=%.1f yaw=%.1f hands=%.1f/%.1f speed=%.0f owed=%.1f"), *Car.ModelId, Hop.By[0], Hop.By[1], FMath::Min(Hop.By[2], Still.By[2]), FMath::Min(Hop.By[3], Still.By[3]),
        Hop.Turn, Hop.By[4], Hop.By[5], From.Goes.Size2D(), GNbOwes);
}

void FPalmBoardNewB::HandOver(APalmVehicle& Car, ACharacter& Who)
{
    UPoseableMeshComponent* const Rider = Car.Rider;
    USkeletalMeshComponent* const Leader = Who.GetMesh();
    const USkeletalMeshComponent* const Shown = NbOutfit(&Who);
    const USkeletalMesh* const Mine = Rider ? Cast<USkeletalMesh>(Rider->GetSkinnedAsset()) : nullptr;
    const USkeletalMesh* const His = Leader ? Leader->GetSkeletalMeshAsset() : nullptr;
    auto* const Motion = Leader && Shown ? Cast<UPalmMotionAnimInstance>(Leader->GetAnimInstance()) : nullptr;
    const AGulfCharacter* const Hero = Cast<AGulfCharacter>(&Who);
    if (!Mine || !His || !Motion || GNbSeen.Car.Get() != &Car || (Hero && Hero->IsDead())) return;
    const FNbSeen Last = GNbSeen, Pictured = GNbShown;
    GNbSeen = GNbShown = FNbSeen();
    // All his layers begin anew, with his shoes on the ground; the first round also tells them where the ground is.
    const auto Anew = [&]
    {
        Motion->bFootReset = true;
        Motion->ResetDynamics(ETeleportType::ResetPhysics);
        Leader->TickAnimation(0.f, false);
        Leader->RefreshBoneTransforms();
        return NbSees(*Shown);
    };
    const FNbHop Own(Last, GPalmBoardHandover != 0 ? Anew() : NbSees(*Shown));
    FNbHop Left = Own;
    int32 Rounds = 0;
    const FReferenceSkeleton &Ref = Mine->GetRefSkeleton(), &Bones = His->GetRefSkeleton();
    const int32 Hip = Ref.FindBoneIndex(TEXT("pelvis")), Root = Hip == INDEX_NONE ? INDEX_NONE : Ref.GetParentIndex(Hip);
    FNbLegRig Rig[2];
    if (GPalmBoardHandover != 0 && Root != INDEX_NONE && Ref.GetParentIndex(Root) == INDEX_NONE && Car.BoardingLimbs.Num() == Ref.GetNum() && Rider->BoneSpaceTransforms.Num() == Ref.GetNum()
        && NbRigLeg(Ref, 0, Rig[0]) && NbRigLeg(Ref, 1, Rig[1]) && Own.Most() < 60.f && FMath::Abs(Last.At[0].Z - NbSees(*Shown).At[0].Z) < 30.)
    {
        // The figure's last pose in the space of his own mesh. The ground is taken off his shoes, and off the hip as much as off the lower one: his own layer puts that back.
        const FTransform Here = Shown->GetComponentTransform();
        TArray<FTransform> Want = Rider->BoneSpaceTransforms;
        const FTransform HipNow = Want[Hip] * Want[Root] * Rider->GetComponentTransform().GetRelativeTransform(Here);
        Want[Root] = Ref.GetRefBonePose()[Root];
        Want[Hip] = HipNow.GetRelativeTransform(Want[Root]);
        FTransform Shoe[2], Asked[2];
        FVector Bend[2];
        double Rise[2] = {0., 0.};
        for (int32 Leg = 0; Leg < 2; ++Leg)
        {
            const FVector Thigh = NbBoneIn(Ref, Want, NbLegNames[Leg][0]).GetLocation(), Knee = NbBoneIn(Ref, Want, NbLegNames[Leg][1]).GetLocation(), Toe = NbBoneIn(Ref, Want, Leg == 0 ? TEXT("ball_l") : TEXT("ball_r")).GetLocation();
            Asked[Leg] = NbBoneIn(Ref, Want, NbLegNames[Leg][2]);
            Bend[Leg] = Knee - (Thigh + Asked[Leg].GetLocation()) * .5;
            if (Bend[Leg].SizeSquared() < 4.) Bend[Leg] = (Toe - Asked[Leg].GetLocation()).GetSafeNormal2D();
            FQuat Flat = FQuat::Identity;
            if (FHitResult Ground; Car.Surface(Here.TransformPosition(Toe), Ground) && Ground.ImpactNormal.Z > .65 && FMath::Abs(Ground.ImpactPoint.Z - Here.GetLocation().Z) < 30.)
            {
                Rise[Leg] = Ground.ImpactPoint.Z - Here.GetLocation().Z;
                Flat = FQuat::FindBetweenNormals(Here.InverseTransformVectorNoScale(Ground.ImpactNormal).GetSafeNormal(), FVector::UpVector);
            }
            Shoe[Leg] = FTransform((Flat * Asked[Leg].GetRotation()).GetNormalized(), Toe + Flat.RotateVector(Asked[Leg].GetLocation() - Toe) - FVector(0., 0., Rise[Leg]));
        }
        TArray<int32> From;
        TArray<bool> Shared;
        Shared.Init(false, Ref.GetNum());
        for (int32 I = 0; I < Bones.GetNum(); ++I)
            if (From.Add(Ref.FindBoneIndex(Bones.GetBoneName(I))); From[I] != INDEX_NONE) Shared[From[I]] = true;
        TArray<FTransform> Base = Want, Space, Got;
        Base[Hip].AddToTranslation(Want[Root].InverseTransformVectorNoScale(FVector(0., 0., -FMath::Min(Rise[0], Rise[1]))));
        const auto InSpace = [&Ref](const TArray<FTransform>& Local, TArray<FTransform>& Out)
        {
            Out.SetNumUninitialized(Local.Num());
            for (int32 I = 0; I < Local.Num(); ++I) Out[I] = Ref.GetParentIndex(I) == INDEX_NONE ? Local[I] : Local[I] * Out[Ref.GetParentIndex(I)];
        };
        Rider->SetRelativeTransform(FTransform::Identity);          // from here on it only does the sums
        while (Rounds < 4)
        {
            ++Rounds;
            Rider->BoneSpaceTransforms = Base;
            for (int32 Leg = 0; Leg < 2; ++Leg) NbLeg(Rider, Rig[Leg], Leg, Shoe[Leg], Bend[Leg], 1.f, .9985 * (Rig[Leg].Femur + Rig[Leg].Shin));
            InSpace(Rider->BoneSpaceTransforms, Space);
            const TArray<FTransform> Plain = Leader->GetBoneSpaceTransforms();
            TArray<FTransform> Pose, At;
            Pose.SetNumUninitialized(Bones.GetNum());
            At.SetNumUninitialized(Bones.GetNum());
            for (int32 I = 0; I < Bones.GetNum(); ++I)
            {
                const int32 Parent = Bones.GetParentIndex(I);
                if (Parent == INDEX_NONE) { Pose[I] = At[I] = Bones.GetRefBonePose()[I]; continue; }
                const bool bBody = From[I] != INDEX_NONE && (From[I] == Hip || Ref.BoneIsChildOf(From[I], Hip));
                Pose[I] = bBody ? Space[From[I]].GetRelativeTransform(At[Parent]) : Plain.IsValidIndex(I) ? Plain[I] : Bones.GetRefBonePose()[I];
                Pose[I].NormalizeRotation();
                At[I] = bBody ? Space[From[I]] : Pose[I] * At[Parent];
            }
            Motion->RisePose = MoveTemp(Pose);
            Motion->RiseSeconds = .35f;
            Left = FNbHop(Last, Anew());
            // What his layers made of it, bone by bone, against what was asked for: the difference goes into the next round.
            Got.SetNumUninitialized(Ref.GetNum());
            for (int32 I = 0; I < Ref.GetNum(); ++I) Got[I] = Shown->GetSocketTransform(Ref.GetBoneName(I), RTS_Component);
            double Off = FVector::Dist(Got[Hip].GetLocation(), HipNow.GetLocation());
            for (int32 Leg = 0; Leg < 2; ++Leg) Off = FMath::Max(Off, FVector::Dist2D(Got[Ref.FindBoneIndex(NbLegNames[Leg][2])].GetLocation(), Asked[Leg].GetLocation()));
            if (Off < .2 || Rounds == 4) break;
            Base[Hip].AddToTranslation(Want[Root].InverseTransformVectorNoScale(HipNow.GetLocation() - Got[Hip].GetLocation()));
            for (int32 I = 0; I < Ref.GetNum(); ++I)
            {
                if (!Shared[I] || (I != Hip && (Car.BoardingLimbs[I] == 1 || Car.BoardingLimbs[I] == 2 || !Ref.BoneIsChildOf(I, Hip)))) continue;
                const FQuat Has = Got[I].GetRelativeTransform(Got[Ref.GetParentIndex(I)]).GetRotation();
                Base[I].SetRotation((Base[I].GetRotation() * Has.Inverse() * Want[I].GetRotation()).GetNormalized());
            }
            for (int32 Leg = 0; Leg < 2; ++Leg)
            {
                const FTransform& Foot = Got[Ref.FindBoneIndex(NbLegNames[Leg][2])];
                const FVector By = Asked[Leg].GetLocation() - Foot.GetLocation();
                Shoe[Leg].AddToTranslation(FVector(By.X, By.Y, 0.));
                Shoe[Leg].SetRotation((FRotator(0., FRotator::NormalizeAxis((Asked[Leg].GetRotation() * Foot.GetRotation().Inverse()).Rotator().Yaw), 0.).Quaternion() * Shoe[Leg].GetRotation()).GetNormalized());
            }
        }
    }
    Left.Or(FNbHop(Pictured, NbSees(*Shown)));
    if (GNbOwes > .5f) Left.Or(GNbOwes);
    // off: how much air there is between him and the box his car drives with; less than nothing is inside it.
    const FVector In = Car.Hull->GetComponentTransform().InverseTransformPosition(Who.GetActorLocation()), Box = Car.Hull->GetScaledBoxExtent();
    const double Off = FMath::Max(FMath::Abs(In.X) - Box.X, FMath::Abs(In.Y) - Box.Y) - Who.GetCapsuleComponent()->GetScaledCapsuleRadius();
    // own: how far his own stance is from it, which he goes over in the next third of a second.
    UE_LOG(LogTemp, Display, TEXT("PALM_BOARD_SEAM id=%s out=1 hip=%.1f head=%.1f foot_l=%.1f foot_r=%.1f yaw=%.1f hands=%.1f/%.1f rounds=%d own=%.1f/%.1f/%.1f/%.1f:%.1f owed=%.1f off=%.1f"), *Car.ModelId, Left.By[0], Left.By[1], Left.By[2], Left.By[3], Left.Turn, Left.By[4], Left.By[5], Rounds,
        Own.By[0], Own.By[1], Own.By[2], Own.By[3], Own.Turn, GNbOwes, Off);
}

bool FPalmBoardNewB::ShutOut(const APalmVehicle& Car)
{
    if (!GNb.bOut || GNb.Car.Get() != &Car) return false;
    const bool bShut = GNb.bShut;
    GNb = FNbState();
    return bShut;
}

bool FPalmBoardNewB::Plan(APalmVehicle& Car)
{
    UPoseableMeshComponent* Rider = Car.Rider;
    const int32 Bones = Car.StandingBones.Num();
    const FNbBody* Body = NbBodyOf(Car.PackRow);
    if (!Body || !Rider || Bones == 0 || Car.SeatedBones.Num() != Bones || Car.BoardingLimbs.Num() != Bones || Rider->BoneSpaceTransforms.Num() != Bones) return false;
    const USkeletalMesh* Mesh = Cast<USkeletalMesh>(Rider->GetSkinnedAsset());
    if (!Mesh) return false;
    for (const TCHAR* Name : {TEXT("pelvis"), TEXT("spine_01"), TEXT("head"), TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"), TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r"),
        TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l"), TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r")})
        if (Rider->GetBoneIndex(Name) == INDEX_NONE) return false;
    FNbState& S = GNb;
    const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
    S.bRight = Car.DoorSide > 0.f;
    S.Start = Car.BoardingStart;
    S.Stood = Car.StandingBones;
    S.Seated = Car.SeatedBones;
    S.Hinge = LeafNow(Car).GetLocation();
    S.Leaf = DoorAt(Car, Car.DoorSide)->GetStaticMesh()->GetBoundingBox();
    if (S.bRight)
    {
        if (!S.Halves.Make(Ref) || S.Halves.Num() != Bones) return false;
        S.Halves.Turn(Car.StandingBones, S.Stood);
        S.Start = FPalmDoorSide::Root(Car.BoardingStart);
        S.Leaf = FPalmDoorSide::Leaf(S.Leaf);
    }
    const FTransform ModelT = Car.ModelRoot->GetComponentTransform();
    const FVector Over(1., S.bRight ? -1. : 1., 1.);
    S.Hung = Car.ModelRoot->GetRelativeTransform();
    if (NbTilts()) S.Street.Set(Over * ModelT.InverseTransformVectorNoScale(FVector::UpVector));
    const auto At = [Rider](FName Name, const FTransform& Root) { return Rider->GetBoneTransformByName(Name, EBoneSpaces::ComponentSpace) * Root; };
    const bool bBalls = Rider->GetBoneIndex(TEXT("ball_l")) != INDEX_NONE && Rider->GetBoneIndex(TEXT("ball_r")) != INDEX_NONE;

    const TArray<FTransform> Keep = Rider->BoneSpaceTransforms;
    const FTransform Start = S.Start;
    Rider->BoneSpaceTransforms = S.Stood;
    FVector P0 = S.Street.Key(At(TEXT("pelvis"), Start).GetLocation());
    FVector A0[2], Hips[2];
    float Yaw0[2];
    for (int32 Leg = 0; Leg < 2; ++Leg)
    {
        const FTransform Ankle = At(NbLegNames[Leg][2], Start);
        A0[Leg] = Ankle.GetLocation();
        Hips[Leg] = At(NbLegNames[Leg][0], Start).GetLocation() - S.Street.Put(P0);
        S.Foot[Leg].Start = A0[Leg];
        S.Foot[Leg].Rot0 = Ankle.GetRotation();
        if (bBalls) S.Foot[Leg].BallLocal = Ankle.InverseTransformPosition(At(Leg == 0 ? TEXT("ball_l") : TEXT("ball_r"), Start).GetLocation());
        Yaw0[Leg] = 0.f;
        const FVector Hip = At(NbLegNames[Leg][0], FTransform::Identity).GetLocation(), Off = FVector::VectorPlaneProject(At(NbLegNames[Leg][1], FTransform::Identity).GetLocation() - Hip, (At(NbLegNames[Leg][2], FTransform::Identity).GetLocation() - Hip).GetSafeNormal());
        S.StoodAim[Leg] = GPalmBoardHandover != 0 && Off.SizeSquared() > 1. ? Off.GetSafeNormal() : FVector::ZeroVector;
    }
    S.UpperArm = float(FVector::Dist(At(TEXT("upperarm_l"), Start).GetLocation(), At(TEXT("lowerarm_l"), Start).GetLocation()));
    S.ArmLen = float(FVector::Dist(At(TEXT("upperarm_l"), Start).GetLocation(), At(TEXT("lowerarm_l"), Start).GetLocation())
        + FVector::Dist(At(TEXT("lowerarm_l"), Start).GetLocation(), At(TEXT("hand_l"), Start).GetLocation()));
    const float Trunk = float(FVector::Dist(At(TEXT("pelvis"), Start).GetLocation(), At(TEXT("head"), Start).GetLocation()));
    Rider->BoneSpaceTransforms = Car.SeatedBones;
    const FVector SeatPelvis = At(TEXT("pelvis"), Car.BoardingSeat).GetLocation();
    FVector SeatAnkle[2];
    for (int32 Leg = 0; Leg < 2; ++Leg)
    {
        const FTransform Ankle = At(NbLegNames[Leg][2], Car.BoardingSeat);
        SeatAnkle[Leg] = Ankle.GetLocation();
        S.Foot[Leg].RotSeat = Ankle.GetRotation();

        const FVector SeatHip = At(NbLegNames[Leg][0], Car.BoardingSeat).GetLocation(), SeatKnee = At(NbLegNames[Leg][1], Car.BoardingSeat).GetLocation();
        S.SeatAim[Leg] = (SeatKnee - (SeatHip + SeatAnkle[Leg]) * .5).GetSafeNormal();
    }
    S.SeatHand[0] = At(TEXT("hand_l"), Car.BoardingSeat).GetLocation();
    S.SeatHand[1] = At(TEXT("hand_r"), Car.BoardingSeat).GetLocation();
    Rider->BoneSpaceTransforms = Keep;

    const auto RefAt = [&Ref](FName Name) { return NbBoneIn(Ref, Ref.GetRefBonePose(), Name); };
    for (int32 Leg = 0; Leg < 2; ++Leg)
    {
        if (!NbRigLeg(Ref, Leg, S.Rig[Leg])) return false;
        const bool bHis = GPalmBoardMeet != 0 && !S.bOut;
        S.bFlies[Leg] = bHis && A0[Leg].Z - A0[1 - Leg].Z > 6.;
        S.HisFemur[Leg] = bHis ? float(S.Stood[Rider->GetBoneIndex(NbLegNames[Leg][1])].GetTranslation().Size()) : S.Rig[Leg].Femur;
        S.HisShin[Leg] = bHis ? float(S.Stood[Rider->GetBoneIndex(NbLegNames[Leg][2])].GetTranslation().Size()) : S.Rig[Leg].Shin;
        if (GPalmBoardHandover != 0) S.Straight[Leg] = FMath::Clamp(float((S.Street.Put(P0) + Hips[Leg] - A0[Leg]).Size()) / (S.HisFemur[Leg] + S.HisShin[Leg]), .98f, .9985f);
        S.Foot[Leg].RefRot = RefAt(NbLegNames[Leg][2]).GetRotation();
        Yaw0[Leg] = float((S.Street.Tip.Inverse() * S.Foot[Leg].Rot0 * S.Foot[Leg].RefRot.Inverse()).Rotator().Yaw) + 90.f;
        S.Foot[Leg].Yaw0 = Yaw0[Leg];
    }

    {
        for (int32 Hand = 0; Hand < 2; ++Hand)
        {
            S.FingerNum[Hand] = 0;
            FVector Curl;
            if (!NbRigHand(Ref, Hand, S.HandRig[Hand], Curl)) continue;
            for (int32 J = 0; J < 12; ++J)
            {
                const int32 Bone = Ref.FindBoneIndex(NbFingerNames[Hand][J]);
                if (Bone == INDEX_NONE || Bone >= Bones) continue;
                const int32 At2 = S.FingerNum[Hand]++;
                S.Finger[Hand][At2] = Bone;
                S.FingerJoint[Hand][At2] = uint8(J % 3);
                S.FingerAxis[Hand][At2] = RefAt(NbFingerNames[Hand][J]).GetRotation().UnrotateVector(Curl);
                S.FingerRest[Hand][At2] = Ref.GetRefBonePose()[Bone].GetRotation();
            }
        }
    }

    S.Stand = S.Stood;
    {
        const int32 PelvisBone = Ref.FindBoneIndex(TEXT("pelvis"));
        for (int32 I = 0; I < Bones; ++I)
        {
            if (Ref.GetParentIndex(I) == INDEX_NONE || I == PelvisBone || PelvisBone == INDEX_NONE || !Ref.BoneIsChildOf(I, PelvisBone)) continue;
            S.Stand[I].SetTranslation(Ref.GetRefBonePose()[I].GetTranslation());
            S.Stand[I].SetScale3D(Ref.GetRefBonePose()[I].GetScale3D());
        }
    }

    S.Neutral = NbUpright(Rider, Ref);
    if (S.bRight)
    {
        // No wheel before that seat: the free hand comes down on the knee.
        const FTransform Was = Rider->GetRelativeTransform();
        Rider->BoneSpaceTransforms = Car.SeatedBones;
        Rider->SetRelativeTransform(Car.BoardingSeat);
        const FVector Hip = At(TEXT("thigh_r"), Car.BoardingSeat).GetLocation(), Knee = At(TEXT("calf_r"), Car.BoardingSeat).GetLocation(), Along = (Knee - Hip).GetSafeNormal();
        NbHand(Rider, S.HandRig[1], 1, FMath::Lerp(Hip, Knee, .66) + FVector(0., 0., 7.5), Along, -FVector::UpVector, FVector(-.4, .7, -.6), 1.f);
        S.Seated = Rider->BoneSpaceTransforms;
        for (int32 I = 0; I < S.FingerNum[1]; ++I)
            S.Seated[S.Finger[1][I]].SetRotation((S.FingerRest[1][I] * FQuat(S.FingerAxis[1][I], FMath::DegreesToRadians(S.FingerJoint[1][I] == 1 ? 22.f : 13.f))).GetNormalized());
        S.SeatHand[1] = At(TEXT("hand_r"), Car.BoardingSeat).GetLocation();
        Rider->SetRelativeTransform(Was);
    }
    Rider->BoneSpaceTransforms = S.Stood;
    const FVector Chest0 = Rider->GetBoneIndex(TEXT("spine_03")) != INDEX_NONE ? S.Street.Key(At(TEXT("spine_03"), Start).GetLocation()) : P0;
    const float HandUp = float(FMath::Max(S.Street.Key(At(TEXT("hand_l"), Start).GetLocation()).Z, S.Street.Key(At(TEXT("hand_r"), Start).GetLocation()).Z) - P0.Z);
    Rider->BoneSpaceTransforms = Keep;

    const FBox LeafBox = S.Leaf;
    const FVector Hinge = S.Hinge;
    const bool bOwn = Body == &NbBodies[0];
    const FVector SeatBy = bOwn ? FVector::ZeroVector : SeatPelvis - FVector(-11.58, -34.6, 47.1);
    const FVector2D EdgeBy = NbEdge(*Body, Hinge, LeafBox);
    const auto Go = [&](double X, double Y)
    {
        const double In = NbRamp(float(Y), -94.f, -58.f);
        return FVector2D(X + FMath::Lerp(EdgeBy.X, SeatBy.X, In), Y + FMath::Lerp(EdgeBy.Y, SeatBy.Y, In));
    };
    const FVector2D Stance = Go(NbStance.X, NbStance.Y), StanceLeft = Go(NbStanceLeft.X, NbStanceLeft.Y), StanceRight = Go(NbStanceRight.X, NbStanceRight.Y), LastStep = Go(-42., -114.);

    float F0 = float(FMath::FindDeltaAngleDegrees(0., (S.Street.Tip.Inverse() * Start.GetRotation()).Rotator().Yaw + 90.));
    F0 = NbStanceFacing + float(FMath::FindDeltaAngleDegrees(double(NbStanceFacing), double(F0)));
    const float FromStance = float(FVector2D::Distance(FVector2D(P0), Stance));

    const auto Tall = [&S](const FVector& V) { return FVector::DotProduct(V, S.Street.Up); };           // up and down in the street
    const float FigureFloor = float(P0.Z - Tall(S.Street.Put(P0) - Start.GetLocation()));
    const float RefAnkle = float(RefAt(NbLegNames[0][2]).GetLocation().Z), RefPelvis = float(RefAt(TEXT("pelvis")).GetLocation().Z);

    S.bTouch = GPalmBoardTouch != 0 && GPalmBoardBodies != 0 && S.HandRig[0].Reach > 0.f;
    const float AnkleUp = S.bTouch ? RefAnkle : FMath::Clamp(float(FMath::Min(A0[0].Z, A0[1].Z)) - FigureFloor, RefAnkle - 1.f, RefAnkle + 1.5f);
    const float PelvisUp = FMath::Clamp(float(P0.Z) - FigureFloor, RefPelvis - 5.f, RefPelvis - .5f);
    // The ground straight under a place in the keys: how high it is there, where that is, and how it lies.
    struct FGround { float High; FVector At, Lies; };
    const auto GroundAt = [&Car, &ModelT, &Over, &S](const FVector2D& Point, float Guess)
    {
        FGround Out{Guess, S.Street.Put(FVector(Point.X, Point.Y, Guess)), S.Street.Up};
        FHitResult Hit;
        if (!Car.Surface(ModelT.TransformPosition(Over * S.Street.Put(FVector(Point.X, Point.Y, Guess + 40.f))), Hit)) return Out;
        Out.At = Over * ModelT.InverseTransformPosition(Hit.ImpactPoint);
        Out.High = float(S.Street.Key(Out.At).Z);
        if (S.Street.bOn && Hit.ImpactNormal.Z > .93) Out.Lies = Over * ModelT.InverseTransformVectorNoScale(Hit.ImpactNormal);        // steeper than that it is the edge of something
        return Out;
    };
    const auto FloorAt = [&GroundAt](const FVector2D& Point, float Guess) { return GroundAt(Point, Guess).High; };
    const float FloorStart = FloorAt(FVector2D(P0), FigureFloor);
    const float Raised = S.bTouch ? .3f : FMath::Clamp(FigureFloor - FloorStart, -2.f, 6.f);          // he comes a finger's breadth above the ground, like everybody on the street, and at the door he stands on it
    S.ToeLate = Body->Ahead > 0.f ? .45f : 0.f;
    for (int32 I = 0; I < 4; ++I)
    {
        const int32 Way = NbGraspAt(I, S.bOut);
        S.Palms[I] = {Way == 5 ? FVector(Body->Touch[2].X + .6, -4.5, Body->Touch[1].Z) : Body->Touch[Way], NbGrasps[Way].Along, NbGrasps[Way].Looks};
    }
    if (S.bOut && GPalmBoardWrist != 0) S.Palms[0].On += Body->Off;
    // The Ronin has a deep pull and a raked window. The animation
    // targets the knuckles, so leave volume for the curled fingers.
    // On the way out the wrist turns and the palm leads at the edge.
    if (S.bTouch && FCString::Strcmp(Body->Key, TEXT("pack:Muscle")) == 0)
    {
        S.Palms[0].On += S.bOut ? FVector(0., 1., 0.) : FVector(0., 3.65, .25);
        S.Palms[1].On += S.bOut ? FVector(5.5, 1.3, 0.) : FVector(.9, .9, 0.);
        S.Palms[2].On += S.bOut ? FVector(.7, -4.65, -1.2) : FVector(.7, -6.45, -1.6);
        S.Palms[3].On += FVector(0., -4.25, 3.1);
    }
    float FloorStance = FloorAt(Stance, 0.f);
    const float FloorSill = FloorAt(LastStep, 0.f);

    // A shoe on the street lies flat on the ground under it, and no nearer to the car than beside its sill. Where the heel would be up on a kerb and the ball beside it, it goes a little aside, to where all of it
    // has the same ground.
    struct FTread { float Floor; FVector On, Lies, Ankle; };
    constexpr float NbThing = 30.f;         // what is so much higher or lower than the ground about is a bench or a wall, and no step
    const auto Tread = [&](const FVector2D& Want, float Toe, float Guess, const FNbFoot* Landing = nullptr)
    {
        const FVector2D Points(FMath::Cos(FMath::DegreesToRadians(Toe)), FMath::Sin(FMath::DegreesToRadians(Toe)));
        const auto Beside = [&](FVector2D Point)
        {
            if (FMath::Abs(Point.X) < Car.Dimensions.X * .5) Point.Y -= FMath::Max(0., S.Street.Put(FVector(Point.X, Point.Y, Guess)).Y + FMath::Abs(Hinge.Y) + 14.);
            return Point;
        };
        const auto Edge = [&](const FVector2D& Point, const FGround& G, float* OutTop)        // how far the ground under heel, ball and tip is off the slope the middle lies on
        {
            double Most = 0.;
            if (OutTop) *OutTop = G.High;
            for (const FVector2D& Of : {FVector2D(-8., 0.), FVector2D(14., 5.), FVector2D(14., -5.), FVector2D(23., 3.), FVector2D(23., -3.)})
            {
                const FVector2D There = Point + Points * Of.X + FVector2D(-Points.Y, Points.X) * Of.Y;
                const float High = FloorAt(There, G.High);
                if (Most > 3. && !OutTop) break;
                if (FMath::Abs(High - G.High) > NbThing) { Most = 99.; continue; }          // he does not stand there, nor on top of it
                Most = FMath::Max(Most, FMath::Abs(High - NbLevel - FVector::DotProduct(G.At - FVector(There.X, There.Y, NbLevel), G.Lies) / FVector::DotProduct(S.Street.Up, G.Lies)));
                if (OutTop) *OutTop = FMath::Max(*OutTop, High);
            }
            return Most;
        };
        FVector2D Point = Beside(Want);
        FGround G = GroundAt(Point, Guess);
        const bool bThing = FMath::Abs(G.High - Guess) > NbThing;
        if (bThing) G = FGround{Guess, S.Street.Put(FVector(Point.X, Point.Y, Guess)), S.Street.Up};
        // A shallow lip can pass the corner probes yet leave the ball hanging over its edge.
        // Use the planned shoe rotation and the same ground plane as the planted ankle.
        const auto Supported = [&](const FGround& Pad)
        {
            if (!Landing || !S.bTouch || !bBalls || (S.bOut && GPalmBoardFlat == 0)) return true;
            const FQuat Rotation = FQuat::FindBetweenNormals(S.Street.Up, Pad.Lies) * S.Street.Tip * Landing->Flat(Toe);
            const FVector Ball = Pad.At + Pad.Lies * (Raised + AnkleUp) + Rotation.RotateVector(Landing->BallLocal);
            const FVector Key = S.Street.Key(Ball);
            const FGround Under = GroundAt(FVector2D(Key), Pad.High);
            return FMath::Abs(FVector::DotProduct(Under.At - Pad.At, Pad.Lies)) <= .65;
        };
        float Top;
        const bool bEdge = Edge(Point, G, &Top) > 3. || bThing;
        if (bEdge || !Supported(G))
        {
            bool bFound = false;
            for (int32 I = 0; !bFound && I < (bEdge ? 32 : 16); ++I)
            {
                const double Round = I * UE_DOUBLE_PI / 4., Far = 6. + 4. * (I / 8);
                const FVector2D Try = Beside(Point + FVector2D(FMath::Cos(Round), FMath::Sin(Round)) * Far);
                // When only a small lip is at issue, keep the step outside the door swing.
                // The planner works in left-door space even when he approaches from the right.
                if ((!bEdge || (Landing && S.bOut)) && (Try.Y > Point.Y + 1.e-4 || (Try - FVector2D(Hinge)).SizeSquared() < (Point - FVector2D(Hinge)).SizeSquared())) continue;
                const FGround There = GroundAt(Try, Guess);
                if (FMath::Abs(There.High - Guess) > NbThing || Edge(Try, There, nullptr) > 3. || ((!bEdge || S.bOut) && !Supported(There))) continue;
                Point = Try;
                G = There;
                bFound = true;
            }
            if (!bFound && bEdge)
            {
                G.At += S.Street.Up * (Top - G.High);
                G.High = Top;
                G.Lies = S.Street.Up;
            }
        }
        return FTread{G.High, G.At, G.Lies, G.At + G.Lies * (Raised + AnkleUp)};
    };
    if (S.Street.bOn)
    {
        // With one shoe on the kerb the hip goes by the lower one.
        const float Left = Tread(StanceLeft, NbStanceToeLeft, FloorStance).Floor, Right = Tread(StanceRight, NbStanceToeRight, FloorStance).Floor;
        if (FMath::Max(FMath::Abs(Left - FloorStance), FMath::Abs(Right - FloorStance)) > 3.f) FloorStance = FMath::Min(Left, Right) + .3f * FMath::Abs(Left - Right);
        if (S.bOut)
        {
            // There he goes on standing and walking: his soles are on the ground, and the hip as low as the leg asks for that has the lower ground. As in his own stance that goes by what is under the ball of the foot.
            FTread Stood[2];
            double Under[2];
            for (int32 Leg = 0; Leg < 2; ++Leg)
            {
                FNbFoot& F = S.Foot[Leg];
                // Sample the ball as well as the heel on his last stride.
                // The same transform will carry the shoe after he lets go.
                Stood[Leg] = Tread(FVector2D(S.Street.Key(A0[Leg])), Yaw0[Leg], FloorStart, &F);
                F.Start = Stood[Leg].On + Stood[Leg].Lies * (Raised + Tall(A0[Leg] - Start.GetLocation()));
                F.Lies0 = Stood[Leg].Lies;
                const FVector Ball = F.Rot0.RotateVector(F.BallLocal);
                F.Rot0 = FQuat::FindBetweenNormals(S.Street.Up, Stood[Leg].Lies) * F.Rot0;
                Under[Leg] = Tall(Stood[Leg].On) + (GPalmBoardHandover != 0 ? Tall(F.Rot0.RotateVector(F.BallLocal) - Ball) : 0.);
                if (GPalmBoardFlat == 0 || !S.bTouch) continue;
                F.Rot0 = FQuat::FindBetweenNormals(S.Street.Up, Stood[Leg].Lies) * S.Street.Tip * F.Flat(Yaw0[Leg]);
                F.Start = Stood[Leg].Ankle + Stood[Leg].Lies * .15;         // a quarter of a centimetre under the sole, where his own shoe is in the next picture
                if (const int32 Toes = Rider->GetBoneIndex(Leg == 0 ? TEXT("ball_l") : TEXT("ball_r")); S.Stand.IsValidIndex(Toes)) S.Stand[Toes].SetRotation(Ref.GetRefBonePose()[Toes].GetRotation());
            }
            P0.Z += FMath::Min(Under[0], Under[1]) + Raised - Tall(Start.GetLocation());
            for (int32 Leg = 0; Leg < 2; ++Leg)
            {
                const FVector Down = S.Street.Put(P0) + Hips[Leg] - S.Foot[Leg].Start;
                const double High = Tall(Down), Most = NbLegMost(S, Leg, 0.f) - .05;
                P0.Z -= FMath::Clamp(High - FMath::Sqrt(FMath::Max(0., Most * Most - (Down - S.Street.Up * High).SizeSquared())), 0., 14.);
            }
        }
    }
    const float Rest = FloorStance + Raised + AnkleUp;
    const float Z0 = FloorStance + Raised + PelvisUp;
    float Near = FloorStance;           // how high the ground is thereabouts
    // One step on the street, from where the shoe is by then. It clears what is on its way: the lift is as high as the edge of a kerb asks for.
    const auto SetDown = [&](int32 Leg, FNbPiece& Pc, const FVector2D& Point, float Toe, float LiftCm)
    {
        const FNbFoot& F = S.Foot[Leg];
        Pc.Num = 1;
        Pc.Lift = LiftCm;
        if (!S.Street.bOn)
        {
            const float Floor = FloorAt(Point, FloorStance);
            Pc.P[0] = FVector(Point.X, Point.Y, Floor + Raised + AnkleUp);
            return Floor;
        }
        const FTread Down = Tread(Point, Toe, Near, &F);
        Pc.P[0] = Down.Ankle;
        Pc.Lies = Down.Lies;
        Pc.Rise = S.Street.Up;
        const FVector From = F.Pieces.Num() > 0 ? F.Pieces.Last().P[F.Pieces.Last().Num - 1] : F.Start;
        const float Was = F.Yaw.K.Num() > 0 ? F.Yaw.K.Last().V : F.Yaw0, Turns = float(FMath::FindDeltaAngleDegrees(double(Was), double(Toe)));
        const auto Asks = [&](double U)         // how far the shoe is under the ground on this way
        {
            const FVector Sole = S.Street.Key(NbStride(From, Pc, U)) - FVector(0., 0., Raised + AnkleUp);
            const double Yaw = FMath::DegreesToRadians(double(Was + Turns * U));
            double Top = -1.e9;
            for (const double Along : {8., -9., 24.})
            {
                const float High = FloorAt(FVector2D(Sole) + FVector2D(FMath::Cos(Yaw), FMath::Sin(Yaw)) * Along, float(Sole.Z));
                if (FMath::Abs(High - Down.Floor) < NbThing) Top = FMath::Max(Top, double(High));
            }
            return Top - Sole.Z;
        };
        if (FMath::Max3(Asks(.15), Asks(.5), Asks(.85)) <= -1.5) return Down.Floor;         // nothing in the way
        const double Climb = Tall(Down.Ankle - From);
        Pc.Climb = float(FMath::Abs(Climb) > .01 ? Climb : .01);
        for (int32 I = 1; I < 8; ++I) Pc.Lift = FMath::Min(26.f, Pc.Lift + FMath::Max(0.f, float((Asks(I * .125) + 1.5) / FMath::Sin(I * .125 * UE_DOUBLE_PI))));
        return Down.Floor;
    };
    const bool bApproach = FromStance > (S.bOut && GPalmBoardKerb != 0 ? 74.f : 45.f) || (GPalmBoardBodies != 0 && !S.bOut && FMath::Abs(F0 - NbStanceFacing) >= 100.f);

    const float ChestAhead = float(FVector2D::DotProduct(FVector2D(Chest0 - P0), FVector2D(FMath::Cos(FMath::DegreesToRadians(F0)), FMath::Sin(FMath::DegreesToRadians(F0)))));
    S.bSettle = S.Neutral.Num() == Bones && (S.bTouch || (bApproach && (ChestAhead > 9.f || HandUp > 5.f)));       // however he stood: the leaf passes his shoulder by a hand's breadth
    S.SettleTo = .45f;
    float Shift = 0.f, FaceBase = 0.f, WayLength = 0.f;
    int32 Steps = 0;
    if (bApproach)
    {

        S.Way.Add(FVector2D(P0));
        for (int32 I = 1; I + 1 < Car.ApproachPoints.Num(); ++I) S.Way.Add(FVector2D(S.Street.Key(Over * Car.ApproachPoints[I])));
        S.Way.Add(Stance);
        S.WayLen.Add(0.f);
        for (int32 I = 1; I < S.Way.Num(); ++I) S.WayLen.Add(S.WayLen[I - 1] + FMath::Max(.01f, float(FVector2D::Distance(S.Way[I - 1], S.Way[I]))));
        WayLength = S.WayLen.Last();
        float Pace = FMath::Clamp(FMath::Max(GNbSpeed[0], GNbSpeed[1]), 0.f, 760.f);
        const float Dur = FMath::Clamp(WayLength / FMath::Max(.62f * Pace, 125.f), .5f, 7.f);
        Pace = FMath::Min(Pace, 2.6f * WayLength / Dur);
        S.bApproach = true;
        const bool bRun = Pace > 300.f;
        S.bRun = bRun;

        S.SettleFrom = FMath::Max(0.f, Dur - (bRun ? .95f : .60f));
        S.SettleTo = Dur - (bRun ? .40f : .05f);
        S.ApproachDur = Dur;
        S.V0 = Pace;
        S.V1 = FMath::Min(bRun ? 100.f : 40.f, .8f * WayLength / Dur);
        Shift = Dur - NbArrive;

        const auto When = [&S, Dur](float Distance)
        {
            float Lo = 0.f, Hi = Dur;
            for (int32 Step = 0; Step < 16; ++Step)
            {
                const float Try = .5f * (Lo + Hi);
                if (S.Along(Try) < Distance) Lo = Try; else Hi = Try;
            }
            return Hi;
        };

        const float Mean = WayLength / Dur;
        int32 N = bRun ? FMath::Max(1, FMath::RoundToInt(WayLength / (75.f + .09f * Mean))) : FMath::Max(1, FMath::CeilToInt(WayLength / 68.f));
        if (GPalmBoardBodies != 0 && !bRun) N = FMath::Max(N, 2);           // one long step leaves the other shoe out of reach, and the hip goes down for it
        const FVector2D Ahead = (S.Way[1] - S.Way[0]).GetSafeNormal();
        const bool bInAir = FMath::Abs(A0[0].Z - A0[1].Z) > 6.;
        // The shoe in the air goes first. With both of them down it is the one that is behind: his body is past it already, and it would hold the hip down for as long as the other one takes.
        const double Leads = FVector2D::DotProduct(FVector2D(A0[0] - A0[1]), Ahead);
        const double Faces = FMath::Cos(FMath::DegreesToRadians(double(F0))) * Ahead.X + FMath::Sin(FMath::DegreesToRadians(double(F0))) * Ahead.Y;
        const bool bEven = GPalmBoardLevel != 0 && S.Street.bOn;
        const bool bBehind = bEven && !bRun && !bInAir && Pace > 60.f && Faces > .5 && FMath::Abs(Leads) > 15. && WayLength / float(N + 1) > 25.f;          // not where one more makes them tiny
        if ((bInAir || bBehind) && ((N - 1) % 2 == 0 ? 0 : 1) != ((bInAir ? A0[0].Z > A0[1].Z : Leads < 0.) ? 0 : 1))
        {
            if (bRun && N > 1 && WayLength / float(N - 1) <= 150.f) --N; else ++N;
        }
        Steps = N;
        const float StepLen = WayLength / float(N);
        const float Lift = bRun ? 14.f : 6.5f;
        float YawNow[2] = {Yaw0[0], Yaw0[1]}, Free[2] = {.02f, .02f}, Landed[2] = {0.f, 0.f};
        float Place[2] = {float(FVector2D::DotProduct(FVector2D(A0[0] - P0), Ahead)), float(FVector2D::DotProduct(FVector2D(A0[1] - P0), Ahead))};
        S.PelZ.Add(0.f, float(P0.Z));

        const auto PaceAt = [&S](float Tm) { return (S.Along(Tm + .01f) - S.Along(Tm - .01f)) / .02f; };
        // On a slope the ground changes by a metre on the way. It is asked for every quarter of a metre, each time from what it was there before.
        constexpr float NbEvery = 25.f;
        TArray<float> Floors;
        if (GPalmBoardWay != 0 && S.Street.bOn)
            for (float D = 0.f, Floor = FloorStart; ; D += NbEvery)
            {
                FVector2D Dir;
                const float High = FloorAt(S.WayPoint(D, Dir), Floor);
                if (FMath::Abs(High - Floor) < NbThing) Floor = High;
                Floors.Add(Floor);
                if (D >= WayLength) break;
            }
        const auto FloorBy = [&](float D)
        {
            const float At = FMath::Clamp(D / NbEvery, 0.f, float(FMath::Max(0, Floors.Num() - 1)));
            const int32 I = FMath::FloorToInt(At);
            return Floors.Num() == 0 ? FloorStance : FMath::Lerp(Floors[I], Floors[FMath::Min(I + 1, Floors.Num() - 1)], At - I);
        };

        const auto StepTo = [&](int32 Leg, float From, float To, const FVector2D& Point, float ToeYaw, float LiftCm, float FoldBy, float Thereabouts)
        {
            Near = Thereabouts;
            FNbPiece Pc;
            Pc.T0 = FMath::Max(From, Free[Leg]);
            Pc.T1 = FMath::Max(To, Pc.T0 + .14f);
            Pc.Fold = FoldBy;
            const float Floor = SetDown(Leg, Pc, Point, ToeYaw, LiftCm);
            Near = FloorStance;
            S.Foot[Leg].Pieces.Add(Pc);
            if (Pc.T1 < Dur - .02f && Pc.T1 > S.PelZ.K.Last().T + .05f) S.PelZ.Add(Pc.T1, Floor + Raised + PelvisUp - 2.5f);
            S.Foot[Leg].Yaw.Add(Pc.T0, YawNow[Leg]);
            YawNow[Leg] += float(FMath::FindDeltaAngleDegrees(double(YawNow[Leg]), double(ToeYaw)));
            S.Foot[Leg].Yaw.Add(Pc.T1, YawNow[Leg]);
            Free[Leg] = Pc.T1 + .03f;
            Landed[Leg] = Pc.T1;
        };

        const auto Reaches = [&](int32 Leg, float Short)          // how far the hip can go past the shoe he came on
        {
            const float Below = float(P0.Z - A0[Leg].Z) - 3.f, Long = float(NbLegMost(S.Rig[Leg]));
            return FMath::Max(12.f, FMath::Sqrt(FMath::Max(0.f, Long * Long - Below * Below)) - Short);
        };

        const float LastDown = Dur - .06f;
        for (int32 K = 1; K <= N; ++K)
        {
            const int32 Leg = (N - K) % 2 == 0 ? 0 : 1;
            float Spot, Up, Down;
            if (bRun)
            {
                Down = LastDown * float(K) / float(N);
                const float Travel = S.Along(Down) - S.Along(LastDown * float(K - 1) / float(N));

                Spot = K == N ? WayLength : FMath::Min(S.Along(Down) + FMath::Min(.2f * Travel, 26.f), WayLength - 6.f);

                const float Quick = NbRamp(PaceAt(When(Place[Leg] + 47.f)), 350.f, 550.f);
                const float Far = K == 2 && bEven ? Reaches(Leg, 16.f) : 1.e3f;          // the shoe he came on is up on its toes already, and leaves before the leg is at its end
                Up = K == 1 ? .02f : FMath::Min(When(FMath::Min(Place[Leg] + 55.f - 15.f * Quick, Place[Leg] + Far)), Landed[1 - Leg] + .01f);
                if (Quick > .5f) S.FlightTo = FMath::Max(S.FlightTo, Down);
            }
            else
            {
                Spot = K == N ? WayLength : StepLen * float(K);
                Up = K == 1 ? .02f : Landed[1 - Leg] + .01f;
                if (K == 2 && bEven && Pace > 190.f) Up = FMath::Min(Up, When(Place[Leg] + Reaches(Leg, 0.f)));          // out of a trot the shoe behind does not wait for the other one to land
                Down = When(Spot - .3f * StepLen);
                if (K == N) Down = FMath::Min(Down, LastDown);
            }
            const float LiftNow = bRun ? FMath::Clamp(Lift * (Spot - Place[Leg]) / 150.f, 5.f, Lift) : Lift;

            const float FoldNow = bRun ? .42f * NbRamp(PaceAt(.5f * (FMath::Max(Up, Free[Leg]) + Down)), 250.f, 600.f) : 0.f;
            if (K == N) StepTo(0, Up, Down, StanceLeft, NbStanceToeLeft, LiftNow, FoldNow, FloorStance);
            else
            {
                FVector2D Dir;
                const FVector2D On = S.WayPoint(Spot, Dir);
                float ToeYaw = float(FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X)));

                const float Turned = K == N - 1 ? .5f : K == N - 2 ? .18f : 0.f;
                if (Turned > 0.f) ToeYaw += Turned * float(FMath::FindDeltaAngleDegrees(double(ToeYaw), double(Leg == 0 ? NbStanceToeLeft : NbStanceToeRight)));
                StepTo(Leg, Up, Down, On + FVector2D(-Dir.Y, Dir.X) * (Leg == 0 ? -9.f : 9.f), ToeYaw, LiftNow, FoldNow, FloorBy(Spot));
            }
            Place[Leg] = Spot;
        }

        {
            const float Up = bRun ? FMath::Min(When(Place[1] + 55.f), Landed[0] + .01f) : Landed[0] + .01f;
            StepTo(1, Up, FMath::Max(Up, Free[1]) + .18f, StanceRight, NbStanceToeRight, 5.f, 0.f, FloorStance);
        }

        if (bRun)
        {
            const auto OnGround = [&S](float Tm) { return S.Foot[0].Moving(Tm) < 0.f || S.Foot[1].Moving(Tm) < 0.f; };
            S.Bob.Add(0.f, 0.f);
            float From = -1.f, Landing = -1.f;
            for (float Tm = 1.f / 240.f; Tm < Dur; Tm += 1.f / 240.f)
            {
                const bool bGround = OnGround(Tm);
                if (!bGround && From < 0.f) From = Tm;
                else if (bGround && From >= 0.f)
                {
                    const float Air = Tm - From, Apex = .5f * (From + Tm);
                    if (Air > .04f && From <= S.FlightTo)
                    {
                        if (Landing > S.Bob.K.Last().T + .02f && From > Landing + .04f) S.Bob.Add(.5f * (Landing + From), -2.f);
                        if (Apex > S.Bob.K.Last().T + .03f) S.Bob.Add(Apex, FMath::Min(981.f * Air * Air / 8.f, 4.5f));
                        Landing = Tm;
                    }
                    From = -1.f;
                }
            }
            S.Bob.Add(S.Bob.K.Last().T + .14f, 0.f);
        }

        if (bRun && Dur > 1.1f)
        {
            S.Brake.Add(Dur - 1.05f, 0.f); S.Brake.Add(Dur - .52f, 13.f); S.Brake.Add(Dur - .22f, 9.f); S.Brake.Add(Dur + .08f, 0.f);

            S.ArmsUp.Add(Dur - .90f, 0.f); S.ArmsUp.Add(Dur - .54f, 1.f); S.ArmsUp.Add(Dur - .30f, .45f); S.ArmsUp.Add(Dur - .10f, 0.f);
        }
        S.LastDir = (S.Way.Last() - S.Way[S.Way.Num() - 2]).GetSafeNormal();

        const float Target[2] = {NbStanceToeLeft, NbStanceToeRight};
        for (int32 Leg = 0; Leg < 2; ++Leg)
        {
            const float Off = YawNow[Leg] - Target[Leg];
            for (FNbKey& Key : S.Foot[Leg].Yaw.K) Key.V -= Off;
            S.Foot[Leg].Yaw0 -= Off;
            Yaw0[Leg] -= Off;
        }

        S.Face.Add(0.f, F0);
        float FaceNow = F0;
        for (int32 I = 0; I + 1 < S.Way.Num(); ++I)
        {
            const float Mid = .5f * (S.WayLen[I] + S.WayLen[I + 1]);
            if (I + 2 == S.Way.Num() && S.WayLen[I + 1] - S.WayLen[I] < 60.f && I > 0) break;
            float Lo = 0.f, Hi = Dur;
            for (int32 Step = 0; Step < 14; ++Step)
            {
                const float Try = .5f * (Lo + Hi);
                if (S.Along(Try) < Mid) Lo = Try; else Hi = Try;
            }
            const FVector2D Dir = (S.Way[I + 1] - S.Way[I]).GetSafeNormal();
            FaceNow += float(FMath::FindDeltaAngleDegrees(double(FaceNow), FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X))));
            if (Hi > S.Face.K.Last().T + .08f && Hi < Dur - .12f) S.Face.Add(Hi, FaceNow);
        }

        const float Late = FMath::Min(When(WayLength - 110.f), Dur - .62f);
        if (Late > S.Face.K.Last().T + .08f && Late < Dur - .12f) S.Face.Add(Late, FaceNow);
        FaceBase = FaceNow + float(FMath::FindDeltaAngleDegrees(double(FaceNow), double(NbStanceFacing))) - NbStanceFacing;
    }

    const bool bFits = (bApproach ? WayLength < (GPalmBoardBodies != 0 ? 1900.f : 1100.f) : FMath::Abs(F0 - NbStanceFacing) < 100.f) && (S.bTouch ? FloorStance > -22.f && FloorStance < 28.f && FMath::Abs(FloorSill - FloorStance) < 22.f : FMath::Abs(FloorStance) < 7.f && FMath::Abs(FloorSill - FloorStance) < 3.f)
        && PelvisUp > 80.f && PelvisUp < 115.f;
    UE_LOG(LogTemp, Display, TEXT("PALM_BNB PLAN id=%s take=%d armed=%d approach=%d settle=%d chest_ahead=%.1f hand_up=%.1f way=%.1f points=%d steps=%d pace=%.1f approach_s=%.3f pelvis=%.1f,%.1f,%.1f stand_z=%.1f rest=%.1f floors=%.1f,%.1f,%.1f figure_floor=%.1f facing=%.1f from_stance=%.1f ankle_l=%.1f,%.1f,%.1f ankle_r=%.1f,%.1f,%.1f toe_yaw=%.1f,%.1f seat_pelvis=%.1f,%.1f,%.1f seat_ankle_l=%.1f,%.1f,%.1f seat_ankle_r=%.1f,%.1f,%.1f seat_hand_l=%.1f,%.1f,%.1f seat_hand_r=%.1f,%.1f,%.1f arm=%.1f trunk=%.1f femur=%.1f shin=%.1f hinge=%.1f,%.1f,%.1f leaf_min=%.1f,%.1f,%.1f leaf_max=%.1f,%.1f,%.1f today_s=%.3f"),
        *Car.ModelId, bFits ? 1 : 0, S.bArmed ? 1 : 0, bApproach ? 1 : 0, S.bSettle ? 1 : 0, ChestAhead, HandUp, WayLength, S.Way.Num(), Steps, S.V0, S.ApproachDur, P0.X, P0.Y, P0.Z, Z0, Rest, FloorStart, FloorStance, FloorSill, FigureFloor, F0, FromStance,
        A0[0].X, A0[0].Y, A0[0].Z, A0[1].X, A0[1].Y, A0[1].Z, Yaw0[0], Yaw0[1],
        SeatPelvis.X, SeatPelvis.Y, SeatPelvis.Z, SeatAnkle[0].X, SeatAnkle[0].Y, SeatAnkle[0].Z, SeatAnkle[1].X, SeatAnkle[1].Y, SeatAnkle[1].Z,
        S.SeatHand[0].X, S.SeatHand[0].Y, S.SeatHand[0].Z, S.SeatHand[1].X, S.SeatHand[1].Y, S.SeatHand[1].Z, S.ArmLen, Trunk, S.Rig[0].Femur, S.Rig[0].Shin,
        Hinge.X, Hinge.Y, Hinge.Z, LeafBox.Min.X, LeafBox.Min.Y, LeafBox.Min.Z, LeafBox.Max.X, LeafBox.Max.Y, LeafBox.Max.Z, Car.BoardingDuration);
    if (!bFits) return false;

    S.PelX.Add(0.f, float(P0.X));
    S.PelY.Add(0.f, float(P0.Y));
    if (!bApproach)
    {
        S.PelZ.Add(0.f, float(P0.Z));
        S.Face.Add(0.f, F0);
    }
    S.Door.Add(0.f, 0.f);
    S.IkLegs.Add(0.f, 1.f);

    // The heights go by the floor, the sill and the seat of the body. Where the roof is high he has less to duck.
    const FPalmCabinRow& Cabin = PalmVehicleCabin::FindCabin(Body->Key);
    const double OverSill = bOwn ? 50. : double(Cabin.FloorZ) + Cabin.SillRise + 14.5, OnFloor = bOwn ? 42. : double(Cabin.FloorZ) + 18.3;
    FNbTrack In;                                // of the way through the doorway: nothing at the street, all of it as he goes in, nothing in the seat
    for (const FNbKey& Key : {FNbKey{1.22f, 0.f}, FNbKey{1.54f, .35f}, FNbKey{1.70f, .75f}, FNbKey{1.86f, 1.f}, FNbKey{2.06f, 1.f}, FNbKey{2.12f, .95f}, FNbKey{2.40f, 0.f}}) In.Add(Key.T, Key.V);
    const auto HipAt = [&](float Time, double Z)
    {
        if (bOwn) return Z;
        return (Z < Z0 - 5. ? SeatPelvis.Z + (Z - 47.1) * (Z0 - SeatPelvis.Z) / FMath::Max(10., Z0 - 47.1) : Z) + Body->Rise * In.At(Time);
    };
    float Duck = 1.f;
    if (!bOwn)
    {
        const double Under = Go(-24., -82.).X, Top = Body->RoofZ - FMath::Max(0., Under - Body->RoofX) * Body->RoofSlope;
        Duck = float(FMath::Clamp(FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp((Top - HipAt(1.88f, 57.) - 4.) / 82., .5, .995))) / 38.7, .35, 1.));
        const FVector2D Wheel = Go(-12., -84.);
        S.Via = FVector(Wheel.X, Wheel.Y, 92. + .8 * SeatBy.Z);
        if (Body->Rise > 0.f) S.KneesIn[1] = FVector(.75, .2, .65);         // up a high sill the knee goes ahead, not into the sill
    }
    if (GPalmBoardBodies != 0) S.KneesIn[0] = FVector(.5, -.2, .84);        // the foot comes in close by the hip there: out of its line, or the knee jumps from one side to the other
    const auto Way = [&](double X, double Y, double Z, double Ahead) { const FVector2D P = Go(X, Y); return FVector(P.X + Ahead * Body->Ahead, P.Y - Ahead * Body->Rise, Z); };
    const double Wide = GPalmBoardBodies != 0 ? 14. : 0.;                   // the last foot comes in that much further round the hip
    const float Late = S.bTouch && S.bRun && !S.bOut ? .30f : 0.f;          // who comes running stops first and reaches then
    S.Tug = S.bTouch && !S.bOut ? .16f + Late : 0.f;
    const auto Beat = [Shift, &S](float Time) { return Shift + NbW(Time) + (Time > NbArrive ? S.Tug : 0.f); };
#define NB_KEY(Track, Time, Value) (Track).Add(Beat(Time), (Value))

#define NB_SEAT(Time) { S.PelX.Add(Beat(Time), float(SeatPelvis.X)); S.PelY.Add(Beat(Time), float(SeatPelvis.Y)); S.PelZ.Add(Beat(Time), float(SeatPelvis.Z)); S.Face.Add(Beat(Time), FaceBase); }
#define NB_PEL(Time, AtX, AtY, AtZ, F) { const FVector2D Hip = Go(AtX, AtY); S.PelX.Add(Beat(Time), float(Hip.X) + Body->Round * In.At(Time)); S.PelY.Add(Beat(Time), float(Hip.Y)); S.PelZ.Add(Beat(Time), float(HipAt(Time, AtZ))); S.Face.Add(Beat(Time), float(F) + FaceBase); }
#define NB_DOOR(Time, Deg) S.Door.Add(Beat(Time), (Deg) * Body->Open / 45.f)
#define NB_DUCK(Time, Deg) S.TiltY.Add(Beat(Time), (Deg) * Duck)
#define NB_TREAD(Leg, From, To, X, Y, Toe, LiftCm) { FNbPiece Pc; Pc.T0 = Beat(From); Pc.T1 = Beat(To); SetDown(Leg, Pc, Go(X, Y), Toe, LiftCm); if (!S.Street.bOn) Pc.P[0].Z = S.bTouch ? FMath::Clamp(float(Pc.P[0].Z), Rest - 22.f, Rest + 22.f) : Rest; S.Foot[Leg].Pieces.Add(Pc); }
#define NB_STEP(Leg, From, To, Point, LiftCm) { FNbPiece Pc; Pc.T0 = Beat(From); Pc.T1 = Beat(To); Pc.Lift = (LiftCm); Pc.Num = 1; Pc.P[0] = (Point); S.Foot[Leg].Pieces.Add(Pc); }
#define NB_PATH3(Leg, From, To, Q1, Q2, Q3, Point) { FNbPiece Pc; Pc.T0 = Beat(From); Pc.T1 = Beat(To); Pc.Lift = 0.f; Pc.Num = 4; Pc.P[0] = (Q1); Pc.P[1] = (Q2); Pc.P[2] = (Q3); Pc.P[3] = (Point); S.Foot[Leg].Pieces.Add(Pc); }
#define NB_TOE(Leg, Time, Deg) S.Foot[Leg].Yaw.Add(Beat(Time), (Deg))
#define NB_HOLD(On, Off, Grip, Pole) S.Holds.Add(FNbHold{Beat(On), Beat(Off), (Grip), (Pole)})
#define NB_KEYS
#include "PalmVehicleBoardingNewB.inl"
#undef NB_KEYS
#undef NB_KEY
#undef NB_SEAT
#undef NB_PEL
#undef NB_DOOR
#undef NB_DUCK
#undef NB_TREAD
#undef NB_STEP
#undef NB_PATH3
#undef NB_TOE
#undef NB_HOLD
    if (S.Holds.Num() != 4 || S.Foot[0].Pieces.Num() == 0 || S.Foot[1].Pieces.Num() == 0) return false;
    if (S.Street.bOn && S.Tug > 0.f)
    {
        // The further he reaches for the handle the lower his head comes, and there the frame of the window leans at him: he goes over to the edge of the leaf sooner.
        const float Sooner = float(NbSooner) * NbRamp(float(NbLeans(S.Street.Up.Z)), .6f, 6.f);
        S.Holds[0].Off -= Sooner;
        S.Holds[1].On -= Sooner;
    }
    S.Odd = !S.Street.bOn ? 0.f : FMath::Max(NbRamp(float(NbLeans(S.Street.Up.Z)), .6f, 3.f), NbRamp(FMath::Abs(FloorStance), 2.f, 8.f));
    // The arm that holds the window frame comes to point the way its elbow should go, and beside a car that leans the elbow would jump over to the other side of it. There it stays behind him.
    if (GPalmBoardElbow != 0 && S.bTouch) S.Holds[2].Pole = FVector(-.83, -.25, -.5);
    for (int32 Leg = 0; Leg < 2; ++Leg)
    {
        if (!S.bOut) S.Foot[Leg].Lies0 = S.Foot[Leg].Pieces[0].Lies;
        for (int32 I = 1; I < S.Foot[Leg].Pieces.Num(); ++I)
            if (S.Foot[Leg].Pieces[I].T0 >= S.Foot[Leg].In0 - 1.e-4f) S.Foot[Leg].Pieces[I].Lies = S.Foot[Leg].Pieces[I - 1].Lies;
        S.Foot[Leg].First0 = S.Foot[Leg].Pieces[0].T0;
        S.Foot[Leg].First1 = S.Foot[Leg].Pieces[0].T1;
    }
    S.Holds[0].On += Late;
    if (Late > 0.f)
    {
        S.ReachFrom = S.ApproachDur - .06f;
        S.GripLean.K[0].T = S.ReachFrom;
        S.GripLean.K[1].T = S.Holds[0].On;
    }
    S.DoorFrom = Beat(NbDoorStart2);
    if (S.bTouch && S.bOut)
    {
        // Played backwards: the leaf waits for the hand to come down its rear edge from the frame, is drawn in by it, and pushed shut with the palm.
        S.Holds[2].On = Beat(1.20f); S.Holds[1].Off = Beat(1.03f); S.Holds[1].On = Beat(.86f); S.Holds[0].Off = Beat(.71f);
        if (GPalmBoardWrist != 0) { S.Holds[1].On = Beat(.93f); S.Holds[0].Off = Beat(.62f); }        // from the edge onto the skin in four or five pictures, not in one
        S.Door = FNbTrack();
        for (const FNbKey& Leaf : {FNbKey{0.f, 0.f}, FNbKey{NbDoorStart2, 0.f}, FNbKey{.54f, 6.5f}, FNbKey{.72f, 23.f}, FNbKey{.84f, 31.5f}, FNbKey{.94f, 39.f}, FNbKey{1.02f, 43.5f}, FNbKey{1.10f, 45.f},
            FNbKey{2.06f, 45.f}, FNbKey{2.17f, 38.5f}, FNbKey{2.28f, 24.5f}, FNbKey{2.36f, 10.5f}, FNbKey{NbEnd2, 0.f}, FNbKey{NbEnd2 + .08f, -15.5f}}) S.Door.Add(Leaf.T > 0.f ? Beat(Leaf.T) : 0.f, Leaf.V * Body->Open / 45.f);
        S.GripLean = FNbTrack();
        for (const FNbKey& Lean : {FNbKey{0.f, 0.f}, FNbKey{.28f, 1.f}, FNbKey{1.04f, 1.f}, FNbKey{1.20f, .6f}, FNbKey{1.62f, .6f}, FNbKey{1.76f, 0.f}, FNbKey{1.86f, 0.f}, FNbKey{2.04f, 1.f}, FNbKey{2.22f, 1.f}, FNbKey{2.40f, 0.f}}) S.GripLean.Add(Beat(Lean.T), Lean.V);
    }
    if (S.Tug > 0.f)
    {
        // The leaf comes at him: the hips go back over the rear foot until it is past, and the other hand comes up, to the waist first and then towards the edge of the roof.
        S.Yield.Add(S.DoorFrom - .02f, 0.f); S.Yield.Add(Beat(.68f), 1.f); S.Yield.Add(Beat(.80f), .75f); S.Yield.Add(Beat(1.04f), 0.f);
        S.IkArmR = FNbTrack();
        for (const FNbKey& Hand : {FNbKey{NbDoorStart2, 0.f}, FNbKey{.80f, .85f}, FNbKey{1.12f, 1.f}, FNbKey{NbEnd2 - .24f, 1.f}, FNbKey{NbEnd2 - .02f, 0.f}}) S.IkArmR.Add(Beat(Hand.T), Hand.V);
        S.RoofFrom = Beat(.92f);
    }
    S.Duration = Beat(NbEnd2);
    S.InFrom = Beat(1.24f);
    S.InTo = Beat(1.84f);

    Car.BoardingDuration = S.Duration + (S.bRight ? NbSlideSeconds : 0.f);
    Car.ApproachFraction = FMath::Clamp((S.DoorFrom / Car.BoardingDuration - .0333f) / .7533f, .05f, .9f);
    S.bPlanned = true;
    GNbTouch = FNbTouch();
    if (S.bRight)
    {
        // Between the last key at the door and his place at the wheel he goes from the one pose to the other.
        Apply(Car, S.Duration - .001f);
        S.Beside = NbSatNow(Rider);
        Rider->BoneSpaceTransforms = Car.SeatedBones;
        Rider->SetRelativeTransform(Car.BoardingSeat);
        S.Wheel = NbSatNow(Rider);
        S.HeelDeg[0] = S.HeelDeg[1] = 0.f;
        GNbTouch = FNbTouch();
    }
    return true;
}

void FPalmBoardNewB::Apply(APalmVehicle& Car, float Clock)
{
    FNbState& S = GNb;
    UPoseableMeshComponent* Rider = Car.Rider;
    constexpr auto Space = EBoneSpaces::ComponentSpace;
    const bool bEnd = Clock >= S.Duration - 1.e-4f;
    const float T = FMath::Clamp(Clock, 0.f, S.Duration);
    const int32 Bones = S.Stood.Num();
    S.Gap = S.Deficit = S.Lean = S.Drop = S.Down = 0.f;
    S.Hold = -1;

    Car.SetDoorOpening(Car.DoorSide, bEnd ? 0.f : FMath::Clamp(S.Door.At(T), 0.f, 66.f) / 66.f);
    const FTransform LeafT = LeafNow(Car);

    const float WT = bEnd ? 1.f : S.WTrunk.At(T);
    const float W[5] = {WT, WT, WT, bEnd ? 1.f : S.WArmL.At(T), bEnd ? 1.f : S.WArmR.At(T)};
    const float Settle = S.bSettle ? .85f * NbRamp(T, S.SettleFrom, S.SettleTo) : 0.f;

    const float ArmsPlain = S.bApproach && S.Neutral.Num() == Bones ? NbRamp(T, 0.f, .24f) : 0.f;
    // It takes him over with his bones as long as they were in the picture before, and grows into its own in a quarter of a second; but the front of a shoe only while that is in the air.
    const bool bGrows = GPalmBoardMeet != 0 && !S.bOut && !bEnd;
    const float His = bGrows ? 1.f - NbRamp(T, 0.f, .25f) : 0.f;
    const int32 Fronts[2] = {bGrows ? Rider->GetBoneIndex(TEXT("ball_l")) : INDEX_NONE, bGrows ? Rider->GetBoneIndex(TEXT("ball_r")) : INDEX_NONE};
    const FNbLegRig Grown[2] = {S.Rig[0], S.Rig[1]};
    for (int32 Leg = 0; Leg < 2 && His > 0.f; ++Leg)
    {
        S.Rig[Leg].Femur = FMath::Lerp(Grown[Leg].Femur, S.HisFemur[Leg], His);
        S.Rig[Leg].Shin = FMath::Lerp(Grown[Leg].Shin, S.HisShin[Leg], His);
    }
    for (int32 Index = 0; Index < Bones; ++Index)
    {
        const int32 Group = FMath::Min<int32>(Car.BoardingLimbs[Index], 4);

        const FTransform& Stood = S.Stand.Num() == Bones ? S.Stand[Index] : S.Stood[Index];
        FTransform Stand = Stood;
        if (Group >= 3) { if (ArmsPlain > 0.f) Stand.Blend(Stood, S.Neutral[Index], ArmsPlain); }
        else if (Settle > 0.f && Group == 0) Stand.Blend(Stood, S.Neutral[Index], Settle);
        const FNbFoot* const Shod = Index == Fronts[0] ? &S.Foot[0] : Index == Fronts[1] ? &S.Foot[1] : nullptr;
        if (const float Long = Shod ? 1.f - NbRamp(T, Shod->First0, Shod->First1) : His; Long > 0.f) Stand.SetTranslation(FMath::Lerp(Stand.GetTranslation(), S.Stood[Index].GetTranslation(), Long));
        Rider->BoneSpaceTransforms[Index].Blend(Stand, S.Seated[Index], FMath::Clamp(W[Group], 0.f, 1.f));
    }
    Rider->MarkRefreshTransformDirty();
    if (bEnd)
    {

        Rider->SetRelativeTransform(Car.BoardingSeat);
        NbLetsGo(S, LeafT);
        GNbTail.Car = &Car;
        Tail(Car, 0.f);
        return;
    }

    const float Facing = S.Face.At(T);
    const FQuat Plain = FRotator(0.f, Facing - 90.f, 0.f).Quaternion();
    FVector Pelvis(S.PelX.At(T), S.PelY.At(T), S.PelZ.At(T) + S.Bob.At(T));
    if (S.Tug > 0.f) Pelvis += FVector(-7., -2., -1.8) * S.Yield.At(T);
    FVector2D WayDir = S.LastDir;
    if (S.bApproach && T < S.ApproachDur)
    {
        FVector2D Dir;
        const FVector2D On = S.WayPoint(S.Along(T), Dir);
        Pelvis.X = On.X;
        Pelvis.Y = On.Y;
        WayDir = Dir;
    }
    else if (S.bApproach && S.V1 > 0.f && T < S.ApproachDur + .55f)
    {

        const float Since = T - S.ApproachDur;
        const float Carry = S.V1 * Since * FMath::Exp(-Since / .10f) * (1.f - NbRamp(Since, .28f, .55f));
        Pelvis.X += S.LastDir.X * Carry;
        Pelvis.Y += S.LastDir.Y * Carry;
    }
    // The street stays where it was when his places on it were measured, however the car gives and nods meanwhile. There he stands upright; on his way through the door he goes over into the lean of the car.
    FTransform Held = FTransform::Identity;
    FQuat RootRot = Plain, Cant = FQuat::Identity;
    FVector High = FVector::UpVector, Upright = FVector::UpVector;          // up on the street, and up for him
    if (S.Street.bOn)
    {
        Held = S.Hung.GetRelativeTransform(Car.ModelRoot->GetRelativeTransform());
        if (S.bRight) Held = FPalmDoorSide::Leaf(Held);
        High = Held.TransformVectorNoScale(S.Street.Up).GetSafeNormal();
        if (const float Out = 1.f - NbRamp(T, S.InFrom, S.InTo); Out > 0.f)
        {
            Pelvis = FMath::Lerp(Pelvis, Held.TransformPosition(S.Street.Put(Pelvis)), Out);
            RootRot = FQuat::Slerp(Plain, Held.GetRotation() * S.Street.Tip * Plain, Out).GetNormalized();
            Cant = RootRot * Plain.Inverse();
            Upright = FMath::Lerp(Upright, High, Out).GetSafeNormal();
        }
    }
    const FVector PelvisCS = Rider->GetBoneLocationByName(TEXT("pelvis"), Space);
    const auto SetRoot = [&]() { Rider->SetRelativeTransform(FTransform(RootRot, Pelvis - RootRot.RotateVector(PelvisCS))); };
    SetRoot();
    const float FacingRad = FMath::DegreesToRadians(Facing);
    const FVector Fwd = Cant.RotateVector(FVector(FMath::Cos(FacingRad), FMath::Sin(FacingRad), 0.f)), Right = Cant.RotateVector(FVector(-FMath::Sin(FacingRad), FMath::Cos(FacingRad), 0.f));
    const auto Model = [&](FName Name) { return Rider->GetRelativeTransform().TransformPosition(Rider->GetBoneLocationByName(Name, EBoneSpaces::ComponentSpace)); };

    const float LegWeight = S.IkLegs.At(T);
    const bool bDeepTrim = S.bTouch && Car.PackRow && FCString::Strcmp(Car.PackRow->Body, TEXT("pack:Muscle")) == 0;
    const auto Sunk = [&](const FNbFoot& F, const FVector& Ankle)
    {
        // The car gives under him and comes up again, and he goes with it. A shoe that is on the street stays there.
        const float Out = F.In1 > F.In0 ? 1.f - NbRamp(T, F.In0, F.In1) : 1.f;
        if (!S.bTouch || Out <= 0.f || !Car.ModelRoot) return Ankle;
        const FVector Over(1., S.bRight ? -1. : 1., 1.);
        return FMath::Lerp(Ankle, Over * Car.ModelRoot->GetRelativeTransform().InverseTransformPosition(S.Hung.TransformPosition(Over * Ankle)), Out);
    };
    const auto Flat = [&](const FNbFoot& F)         // the shoe on the ground where it is
    {
        return S.Street.bOn ? FQuat::FindBetweenNormals(S.Street.Up, F.Lies(T)) * S.Street.Tip * F.Flat(F.Yaw.At(T)) : F.Flat(F.Yaw.At(T));
    };
    const auto Rises = [&High](const FVector& V) { return FVector::DotProduct(V, High); };
    FTransform Shoe[2];
    float Lower = 0.f, Bent[2] = {0.f, 0.f};
    FVector About[2] = {FVector::RightVector, FVector::RightVector};         // the heel over the toes, and about what
    for (int32 Leg = 0; Leg < 2; ++Leg)
    {
        const FNbFoot& F = S.Foot[Leg];
        FVector Ankle = Sunk(F, F.At(T));
        const FQuat Street = Held.GetRotation() * FQuat::Slerp(F.Rot0, Flat(F), T <= F.First0 ? 0.f : NbRamp(T, F.First0, F.First1));
        // Where he steps far ahead the open leaf is close by: the toes point in at the doorway until they are past it, and only then ahead.
        const float Turns = S.bTouch ? FMath::Lerp(F.In0, F.In1, S.ToeLate) : F.In0;
        FQuat Rot = FQuat::Slerp(Street, F.RotSeat, F.In1 > F.In0 ? NbRamp(T, Turns, F.In1) : 0.f);
        const float Moves = F.Moving(T);
        const bool bStreet = T < F.In0;
        const FVector Hip = Model(NbLegNames[Leg][0]);
        const float MaxReach = float(NbLegMost(S, Leg, T));
        const bool bPace = S.bRun && T < S.FlightTo;
        float Carried = 0.f;
        S.bAir[Leg] = false;
        FVector Tiptoe = FVector::ZeroVector;
        if (S.bOut && Moves >= 0.f)
            for (int32 I = 0; I < S.Heels[Leg].Num(); ++I)
                if (F.Pieces[I].T0 == Moves) { S.HeelDeg[Leg] = S.Heels[Leg][I].Deg; S.HeelAxis[Leg] = S.Heels[Leg][I].Axis; S.HeelOffset[Leg] = S.Heels[Leg][I].Offset; }
        if (bStreet && Moves < 0.f && S.bFlies[Leg] && T <= F.First0)
        {
            Ankle = Hip + (Ankle - Hip).GetClampedToMaxSize(MaxReach);          // it comes along, and has no heel to lift
            S.HeelDeg[Leg] = 0.f;
        }
        else if (bStreet && Moves < 0.f)
        {
            float Deg = 0.f;
            const FVector Arm = -Street.RotateVector(F.BallLocal);
            const FVector Ball = Ankle - Arm;
            FVector Axis = FVector::CrossProduct(High, FVector::VectorPlaneProject(-Arm, High).GetSafeNormal()).GetSafeNormal();
            if (Rises(FQuat(Axis, .2f).RotateVector(Arm) - Arm) < 0.) Axis = -Axis;
            const auto Lifted = [&](float D) { return Ball + FQuat(Axis, FMath::DegreesToRadians(D)).RotateVector(Arm); };
            if (FVector::Dist(Hip, Ankle) > MaxReach)
            {
                float Lo = 0.f, Hi = 50.f;
                if (FVector::Dist(Hip, Lifted(Hi)) > MaxReach) Lo = Hi;
                else for (int32 Step = 0; Step < 10; ++Step)
                {
                    const float Mid = .5f * (Lo + Hi);
                    if (FVector::Dist(Hip, Lifted(Mid)) > MaxReach) Lo = Mid; else Hi = Mid;
                }
                Deg = Hi;
            }
            if (GPalmBoardLevel != 0 && !S.bOut && S.Street.bOn && Deg > 0.f)
            {
                // He has just come down on the whole shoe, his hip low for it. The hip goes up as it comes over the shoe, not in the frame after: the heel takes its time.
                float Down = 0.f;
                for (const FNbPiece& Pc : F.Pieces) if (Pc.T1 <= T) Down = Pc.T1;
                if (Down > S.FlightTo) Deg *= NbRamp(T, Down, Down + .16f);
            }
            S.HeelDeg[Leg] = Deg;
            S.HeelAxis[Leg] = Axis;
            S.HeelOffset[Leg] = Lifted(Deg) - Ankle;
            Ankle += S.HeelOffset[Leg];
            Rot = FQuat(Axis, FMath::DegreesToRadians(Deg)) * Rot;
            Bent[Leg] = Deg;
            About[Leg] = Axis;
        }
        else if (Moves >= 0.f && S.HeelDeg[Leg] > .01f)
        {
            const float Left = 1.f - NbRamp(T, Moves, Moves + .14f);
            Ankle += S.HeelOffset[Leg] * Left;
            Rot = FQuat(S.HeelAxis[Leg], FMath::DegreesToRadians(S.HeelDeg[Leg] * Left)) * Rot;
            Carried = Bent[Leg] = S.HeelDeg[Leg] * Left;
            About[Leg] = S.HeelAxis[Leg];
            if (Left <= 0.f) S.HeelDeg[Leg] = 0.f;
        }
        else if (Moves < 0.f) S.HeelDeg[Leg] = 0.f;
        if (const float Lands = GPalmBoardLevel != 0 && S.bOut && bStreet && Moves >= 0.f ? NbRamp(T, F.Piece(T)->T1 - .12f, F.Piece(T)->T1) : 0.f; Lands > 0.f)
        {
            // Played backwards he leaves from the ball of the foot, the heel as high as it was on the ground, and it comes down while the shoe is in the air.
            if (const int32 I = int32(F.Piece(T) - F.Pieces.GetData()); S.Tips[Leg].IsValidIndex(I) && S.Tips[Leg][I].Deg > .01f)
            {
                const float Deg = S.Tips[Leg][I].Deg * Lands;
                Tiptoe = S.Tips[Leg][I].Offset;
                Ankle += Tiptoe * Lands;
                Rot = FQuat(S.Tips[Leg][I].Axis, FMath::DegreesToRadians(Deg)) * Rot;
                if (Deg > Carried) About[Leg] = S.Tips[Leg][I].Axis;
                Carried = Bent[Leg] = FMath::Max(Carried, Deg);
            }
        }

        {
            const FNbPiece* Piece = bStreet ? F.Piece(T) : nullptr;
            float Most = MaxReach, Lead = 1.e6f;
            if (Piece && Piece->Fold > 0.f)
            {
                const float U = FMath::Clamp((T - Piece->T0) / FMath::Max(Piece->T1 - Piece->T0, 1.e-3f), 0.f, 1.f);

                const float Bump = U <= .5f ? FMath::Sin(U * PI) : FMath::Square(FMath::Square(FMath::Sin(U * PI)));
                Most = MaxReach - Piece->Fold * Bump * (S.Rig[Leg].Femur + S.Rig[Leg].Shin);

                if (U > .5f) Lead = FMath::Lerp(38.f, 1.e3f, NbRamp(U, .85f, 1.f));
                if (T >= F.First1)
                {
                    const float Pitch = 150.f * Piece->Fold * FMath::Sin(FMath::Min(U * 1.6f, 1.f) * PI);
                    if (Pitch > Carried)
                    {
                        const FVector Arm = -Street.RotateVector(F.BallLocal);
                        FVector Axis = FVector::CrossProduct(High, FVector::VectorPlaneProject(-Arm, High).GetSafeNormal()).GetSafeNormal();
                        if (Rises(FQuat(Axis, .2f).RotateVector(Arm) - Arm) < 0.) Axis = -Axis;
                        Rot = FQuat(Axis, FMath::DegreesToRadians(Pitch - Carried)) * Rot;
                    }
                }
            }
            if (bStreet && ((Piece && Piece->Fold > 0.f) || (Moves < 0.f && bPace)) && FVector::Dist(Hip, Ankle) > Most)
            {
                const double Falls = Rises(Ankle - Hip);
                const FVector Out = (Ankle - Hip - High * Falls).GetClampedToMaxSize(FMath::Min(.75 * Most, double(Lead)));
                Ankle = Hip + Out + High * FMath::Max(Falls, .02 - FMath::Sqrt(FMath::Max(0., double(Most) * Most - Out.SizeSquared())));
                if (Moves < 0.f) S.bAir[Leg] = true;
            }
        }
        // A planted heel rolls about the toe joint, slightly above the
        // rubber tread. Keep the outside of the shoe on the slope as it bends.
        if (bDeepTrim && S.Street.bOn && T < F.In1)
        {
            const float Roll = NbRamp(Bent[Leg], 0.f, 27.f);
            const float Weight = NbRamp(T, 0.f, .12f) * (1.f - NbRamp(T, F.In0, F.In1));
            Ankle += High * ((.19 + 1.04 * Roll) * Weight);
        }
        Shoe[Leg] = FTransform(Rot, Ankle);
        S.Ask[Leg] = Ankle;
        S.bStands[Leg] = Moves < 0.f && !S.bAir[Leg];
        const bool bIn = GPalmBoardLevel != 0 && !S.bOut && S.Street.bOn;
        if (!bPace && (Moves < 0.f || (GPalmBoardBodies != 0 && (bStreet || (bIn && F.Piece(T))))))
        {
            if (T < S.OwedAt[Leg]) S.Owed[Leg] = S.Sinks[Leg] = S.OwedAt[Leg] = 0.f;          // the plan is tried out at late moments first: from the top nothing is owed
            const auto Short = [&](const FVector& On)
            {
                const double Above = FVector::DotProduct(Hip - On, Upright);
                const float Vertical = float(FMath::Sqrt(FMath::Max(0., double(MaxReach) * MaxReach - (Hip - On - Upright * Above).SizeSquared())));
                return FMath::Min(float(Above) - Vertical, 24.f);
            };
            if (Moves < 0.f)
            {
                const float Now = Short(Ankle), Since = T - S.OwedAt[Leg];
                S.Sinks[Leg] = Since > .001f && Since < .1f ? FMath::Clamp((FMath::Max(0.f, Now) - FMath::Max(0.f, S.Owed[Leg])) / Since, 0.f, 1000.f) : 0.f;
                S.OwedAt[Leg] = T;
                Lower = FMath::Max(Lower, S.Owed[Leg] = Now);
            }
            else
            {
                // The hip comes up from the shoe that leaves and goes down to the one that lands over a moment, not in the frame it happens.
                const FNbPiece& Step = *F.Piece(T);
                const bool bNever = S.bFlies[Leg] && Step.T0 <= F.First0;          // it was in the air when he came: he has not stood on it, and does not go down for it
                const float Leaves = bNever ? 0.f : 1.f - NbRamp(T, Step.T0, Step.T0 + .16f), Lands = bStreet ? NbRamp(T, Step.T1 - .12f, Step.T1) : 0.f;
                const FVector There = Sunk(F, Step.P[Step.Num - 1]) + Tiptoe;
                // Getting in it is up by what it was down for the shoe when that left, and by the bit it still sinks on: the place itself is further behind him with every frame. On a short step both at once.
                if (bIn) Lower = FMath::Max3(Lower, Leaves * FMath::Min(S.Owed[Leg] + S.Sinks[Leg] * .035f * (1.f - FMath::Exp((S.OwedAt[Leg] - T) / .035f)), 24.f), Lands * Short(There));
                else Lower = FMath::Max(Lower, Leaves >= Lands ? Leaves * Short(Sunk(F, F.At(Step.T0) + S.HeelOffset[Leg])) : Lands * Short(There));
            }
        }
    }
    S.Drop = FMath::Clamp(Lower, 0.f, 24.f) * LegWeight;
    S.Deficit = FMath::Max(0.f, Lower - 24.f);
    Pelvis -= Upright * S.Drop;
    SetRoot();

    const auto TurnSpine = [&](const FQuat& InModel)
    {
        FTransform Spine = Rider->GetBoneTransformByName(TEXT("spine_01"), Space);
        Spine.SetRotation((RootRot.Inverse() * InModel * RootRot * Spine.GetRotation()).GetNormalized());
        Rider->SetBoneTransformByName(TEXT("spine_01"), Spine, Space);
    };
    FVector Tilt(S.TiltX.At(T), S.TiltY.At(T), 0.f);
    const float Brake = S.Brake.At(T);
    if (Brake > .01f) Tilt -= FVector(WayDir.X, WayDir.Y, 0.f) * Brake;
    const float Twist = S.Twist.At(T);
    if (Tilt.Size() > .01f || FMath::Abs(Twist) > .01f)
    {
        FQuat Turn = FQuat(FVector::UpVector, FMath::DegreesToRadians(Twist));
        if (Tilt.Size() > .01f) Turn = FQuat(FVector::CrossProduct(FVector::UpVector, Tilt.GetSafeNormal()), FMath::DegreesToRadians(float(Tilt.Size()))) * Turn;
        TurnSpine(Cant * Turn * Cant.Inverse());
    }

    {
        const float Fade = (1.f - NbRamp(T, S.SwingOff - .24f, S.SwingOff)) * (GPalmBoardHandover != 0 ? NbRamp(T, 0.f, .24f) : 1.f);         // out of the arms he came with, not on top of them
        if (Fade > .001f)
        {
            const float Sep = float(FVector::DotProduct(Shoe[1].GetLocation() - Shoe[0].GetLocation(), Fwd));
            const float Swing = FMath::Clamp(.40f * Sep, -42.f, 42.f) * Fade;
            const float Run = S.bRun ? 1.f - NbRamp(T, S.ApproachDur - .55f, S.ApproachDur + .05f) : 0.f;

            const float Up = S.ArmsUp.At(T);
            const float Flex = (S.bApproach ? FMath::Max(0.f, FMath::Lerp(12.f, 72.f, Run) - 14.f * Up) : 0.f) * Fade;
            const FVector Across = (Rider->GetBoneLocationByName(TEXT("upperarm_r"), Space) - Rider->GetBoneLocationByName(TEXT("upperarm_l"), Space)).GetSafeNormal();
            for (int32 Arm = 0; Arm < 2 && !Across.IsNearlyZero(); ++Arm)
            {
                const FName UpperName = Arm == 0 ? TEXT("upperarm_l") : TEXT("upperarm_r"), LowerName = Arm == 0 ? TEXT("lowerarm_l") : TEXT("lowerarm_r"), HandName = Arm == 0 ? TEXT("hand_l") : TEXT("hand_r");
                FTransform Upper = Rider->GetBoneTransformByName(UpperName, Space);
                const FVector Hang = Rider->GetBoneLocationByName(HandName, Space) - Upper.GetLocation();
                const float Ahead = FQuat(Across, .2f).RotateVector(Hang).Y > Hang.Y ? 1.f : -1.f;
                const float Mine = FMath::Max((Arm == 0 ? Swing : S.Free.At(T) * Fade - Swing) - 24.f * Up * Fade, -50.f);
                FQuat Turn = FQuat(Across, FMath::DegreesToRadians(Mine) * Ahead);
                const float Out = 5.f * Up * Fade;
                if (Out > .01f)
                {
                    const float Side = Upper.GetLocation().X > 0. ? 1.f : -1.f;
                    const float Away = FQuat(FVector::YAxisVector, .2f).RotateVector(Hang).X * Side > Hang.X * Side ? 1.f : -1.f;
                    Turn = FQuat(FVector::YAxisVector, FMath::DegreesToRadians(Out) * Away) * Turn;
                }
                Upper.SetRotation((Turn * Upper.GetRotation()).GetNormalized());
                Rider->SetBoneTransformByName(UpperName, Upper, Space);
                const float Bend = Flex + .3f * FMath::Max(0.f, Mine);
                if (Bend > .01f)
                {
                    FTransform Fore = Rider->GetBoneTransformByName(LowerName, Space);
                    Fore.SetRotation((FQuat(Across, FMath::DegreesToRadians(Bend) * Ahead) * Fore.GetRotation()).GetNormalized());
                    Rider->SetBoneTransformByName(LowerName, Fore, Space);
                }
            }
        }
    }

    const FNbHold& H0 = S.Holds[0];
    const FNbHold& H1 = S.Holds[1];
    const FNbHold& HF = S.Holds[2];
    const FNbHold& H2 = S.Holds[3];
    FVector Grip = LeafT.TransformPosition(H0.Grip), Pole = H0.Pole;
    float ArmWeight = 1.f, Between = 0.f;
    const bool bOnDoor = true;
    int32 Left = 0, Next = 0;       // which place the hand leaves, which one it goes to
    FVector Clear = FVector::ZeroVector;
    if (T < H0.On + .06f) Clear = (S.bOut ? FVector(1., 6., 0.) : FVector(0., 4.5, -4.5)) * (1.f - NbRamp(T, H0.On - .10f, H0.On + .06f));
    if (T < H0.On) ArmWeight = NbRamp(T, S.ReachFrom, H0.On);
    else if (T <= H0.Off) S.Hold = 0;
    else if (T < H1.On)
    {
        const float Slide = NbRamp(T, H0.Off, H1.On);
        Grip = LeafT.TransformPosition(FMath::Lerp(H0.Grip, H1.Grip, Slide));
        Pole = FMath::Lerp(H0.Pole, H1.Pole, Slide).GetSafeNormal();
        S.Hold = 0;
        Next = 1;
        Between = Slide;
        Clear = (S.bOut ? FVector(9., 4., 0.) : FVector(0., 4., -2.)) * FMath::Sin(Slide * PI);
    }
    else if (T <= H1.Off) { Grip = LeafT.TransformPosition(H1.Grip); Pole = H1.Pole; S.Hold = 1; Left = Next = 1; }
    else if (T < HF.On)
    {
        const float Slide = NbRamp(T, H1.Off, HF.On);
        Grip = LeafT.TransformPosition(FMath::Lerp(H1.Grip, HF.Grip, Slide));
        Pole = FMath::Lerp(H1.Pole, HF.Pole, Slide).GetSafeNormal();
        S.Hold = 1;
        Left = 1;
        Next = 2;
        Between = Slide;
        Clear = (S.bOut ? FVector(3., 0., 0.) : FVector(10., 1., 0.)) * FMath::Sin(Slide * PI);
    }
    else if (T <= HF.Off) { Grip = LeafT.TransformPosition(HF.Grip); Pole = HF.Pole; S.Hold = 2; Left = Next = 2; }
    else if (T < H2.On)
    {

        const float Go = NbRamp(T, HF.Off, H2.On);
        Grip = LeafT.TransformPosition(FMath::Lerp(HF.Grip, H2.Grip, Go) + FVector(0.f, -7.f * FMath::Sin(Go * PI), 0.f));
        Pole = FMath::Lerp(HF.Pole, H2.Pole, Go).GetSafeNormal();
        Left = 2;
        Next = 3;
        Between = Go;
        Clear = FVector(0., -7., 0.) * FMath::Sin(Go * PI);
    }
    else { Grip = LeafT.TransformPosition(H2.Grip); Pole = H2.Pole; S.Hold = 3; Left = Next = 3; }
    FNbPalm Lay, Laid;
    if (S.bTouch)
    {
        const FNbPalm &A = S.Palms[Left], &B = S.Palms[Next];
        FVector On = FMath::Lerp(A.On, B.On, Between) + Clear;
        FQuat Turned = FQuat::Slerp(NbFrame(A.Along, A.Looks), NbFrame(B.Along, B.Looks), Between);
        if (const float Lifts = S.Tug > 0.f ? NbRamp(T, H0.On + .04f, S.DoorFrom) * (1.f - NbRamp(T, S.DoorFrom + .06f, S.DoorFrom + .28f)) : 0.f; Lifts > .001f)
        {
            // The flap gives before the door does: the wrist comes up round the fingers behind it.
            const FQuat Up(FVector::XAxisVector, FMath::DegreesToRadians(13.f * Lifts));
            const FVector Round = S.Palms[0].On + S.Palms[0].Along * 5.;
            On = Round + Up.RotateVector(On - Round);
            Turned = Up * Turned;
        }
        Turned = LeafT.GetRotation() * Turned;
        Lay = {LeafT.TransformPosition(On), Turned.GetAxisX(), Turned.GetAxisZ()};
        Grip = Lay.On - Lay.Along * S.HandRig[0].Reach * .9 - Lay.Looks * 3.2;         // the wrist
        Laid = Lay;
        if (Next == 3)      // with the leaf nearly shut there is no room for the elbow outside of him
            Pole = FMath::Lerp(Pole, NbElbowIn, 1.f - NbRamp(FMath::Abs(float(FRotator::NormalizeAxis(LeafT.Rotator().Yaw - 180.))), 4.f, 30.f)).GetSafeNormal();
    }

    // Fingers and forearm go the same way or the wrist is bent. Further than it goes it does not bend: there the hand turns on its palm. Where the elbow is depends on the wrist, so it takes a few rounds.
    const float Turns = GPalmBoardWrist != 0 && S.bTouch && S.bOut ? Next < 2 ? 1.f : Left < 2 ? 1.f - Between : 0.f : 0.f;
    const auto Eases = [&](const FVector& Shoulder)
    {
        if (Turns <= .001f) return;
        const double Most = FMath::DegreesToRadians(60.), Whole = S.ArmLen, Upper = S.UpperArm;
        const FVector Across = FVector::CrossProduct(Laid.Looks, Laid.Along);
        double By = 0.;
        for (int32 Round = 0; Round < 6; ++Round)
        {
            const FVector Along = Laid.Along * FMath::Cos(By) + Across * FMath::Sin(By), Wrist = Laid.On - Along * S.HandRig[0].Reach * .9 - Laid.Looks * 3.2, Dir = (Wrist - Shoulder).GetSafeNormal();
            const double Far = FMath::Clamp(FVector::Dist(Wrist, Shoulder), FMath::Abs(2. * Upper - Whole) + .01, Whole - .01), Up = (Upper * Upper + Far * Far - FMath::Square(Whole - Upper)) / (2. * Far);
            const FVector Fore = (Dir * (Far - Up) - FVector::VectorPlaneProject(Pole, Dir).GetSafeNormal() * FMath::Sqrt(FMath::Max(0., Upper * Upper - Up * Up))).GetSafeNormal();
            const double Fa = FVector::DotProduct(Fore, Laid.Along), Fb = FVector::DotProduct(Fore, Across), To = FMath::Atan2(Fb, Fa);
            // As little as it can and as far as it must: what a degree more of the one is worth against the other.
            const auto Costs = [&](double Turn) { return .04 * Turn * Turn + FMath::Square(FMath::Max(0., FMath::Acos(FMath::Clamp(Fa * FMath::Cos(Turn) + Fb * FMath::Sin(Turn), -1., 1.)) - Most)); };
            double Lo = 0., Hi = To;
            for (int32 Step = 0; Step < 14; ++Step)
            {
                const double A = FMath::Lerp(Lo, Hi, 1. / 3.), B = FMath::Lerp(Lo, Hi, 2. / 3.);
                if (Costs(A) < Costs(B)) Hi = B; else Lo = A;
            }
            By = FMath::Lerp(By, .5 * (Lo + Hi), Round == 0 ? 1. : .7);
        }
        Lay.Along = Laid.Along * FMath::Cos(By * Turns) + Across * FMath::Sin(By * Turns);
        Grip = Lay.On - Lay.Along * S.HandRig[0].Reach * .9 - Lay.Looks * 3.2;
    };
    Eases(Model(TEXT("upperarm_l")));
    const float LeanWeight = S.GripLean.At(T);
    if (GPalmBoardLevel != 0 && S.bOut && S.bTouch && T < H0.On)
    {
        // The door is shut and he walks away from it: he straightens up from where he let go, and does not bend after the handle.
        const float Still = NbRamp(T, 0.f, H0.On);
        S.Down = S.LetDown * Still;
        S.Lean = S.LetLean * Still;
        const FVector Axis = FVector::CrossProduct(Upright, FVector::VectorPlaneProject(Grip - Pelvis, Upright).GetSafeNormal()).GetSafeNormal();
        Pelvis -= Upright * S.Down;
        SetRoot();
        if (S.Lean > .01f && !Axis.IsNearlyZero()) TurnSpine(FQuat(Axis, FMath::DegreesToRadians(S.Lean)));
    }
    else if (LeanWeight > .001f && ArmWeight > .001f && bOnDoor)
    {
        const FVector Pivot = Model(TEXT("spine_01")), Shoulder = Model(TEXT("upperarm_l"));
        const FVector Toward = FVector::VectorPlaneProject(Grip - Pelvis, Upright).GetSafeNormal();
        const FVector Axis = FVector::CrossProduct(Upright, Toward).GetSafeNormal();
        const auto Short = [&](float Deg)
        {
            const FVector At = Pivot + FQuat(Axis, FMath::DegreesToRadians(Deg)).RotateVector(Shoulder - Pivot);
            return float(FVector::Dist(At, Grip)) - (S.bTouch ? 0.f : 8.f) - S.ArmLen * .955f;
        };
        float Lean = 0.f;
        if (Turns > .001f)
            for (int32 Round = 0; Round < 3; ++Round)       // bent over to the hand the arm comes from elsewhere, and the hand turns again
            {
                float Lo = 0.f, Hi = Short(0.f) > 0.f ? 39.f : 0.f;
                for (int32 Step = 0; Step < 10 && Hi > 0.f; ++Step) { const float Mid = .5f * (Lo + Hi); if (Short(Mid) > 0.f) Lo = Mid; else Hi = Mid; }
                Eases(Pivot + FQuat(Axis, FMath::DegreesToRadians(Hi * LeanWeight)).RotateVector(Shoulder - Pivot));
            }
        if (!Axis.IsNearlyZero() && Short(0.f) > 0.f)
        {
            const float Most = S.bTouch ? 39.f : 33.f;
            float Lo = 0.f, Hi = Most;
            if (Short(Hi) > 0.f) Lo = Hi;
            else for (int32 Step = 0; Step < 10; ++Step)
            {
                const float Mid = .5f * (Lo + Hi);
                if (Short(Mid) > 0.f) Lo = Mid; else Hi = Mid;
            }
            if (Lo == Hi && S.Odd > 0.f)
            {
                // Bent as far as he goes he is still too high up, on a kerb or above the car: he goes down in the knees.
                const FVector To = Pivot + FQuat(Axis, FMath::DegreesToRadians(Most)).RotateVector(Shoulder - Pivot) - Grip;
                const double Tall = FVector::DotProduct(To, Upright), Arm = S.ArmLen * .955;
                S.Down = float(FMath::Clamp(Tall - FMath::Sqrt(FMath::Max(0., Arm * Arm - (To - Upright * Tall).SizeSquared())), 0., 18.) * S.Odd * LeanWeight);
                Pelvis -= Upright * S.Down;
                SetRoot();
            }
            Lean = FMath::Min(Most, Hi + .5f);
        }
        S.Lean = Lean * LeanWeight;
        if (S.Lean > .01f) TurnSpine(FQuat(Axis, FMath::DegreesToRadians(S.Lean)));
    }
    const float Nod = S.Nod.At(T);
    if (Nod > .05f)
    {
        const FQuat Down = RootRot.Inverse() * FQuat(Right, FMath::DegreesToRadians(Nod * .5f)) * RootRot;
        for (const TCHAR* Name : {TEXT("neck_01"), TEXT("head")})
        {
            if (Rider->GetBoneIndex(Name) == INDEX_NONE) continue;
            FTransform Bone = Rider->GetBoneTransformByName(Name, Space);
            Bone.SetRotation((Down * Bone.GetRotation()).GetNormalized());
            Rider->SetBoneTransformByName(Name, Bone, Space);
        }
    }

    // The rear edge of the leaf swings close by him. Where there is no room for his head or a shoulder he moves out of its way, a little.
    const FNbBody* const Room = GPalmBoardRoom != 0 ? NbBodyOf(Car.PackRow) : nullptr;
    if (Room)
    {
        const struct { FVector At; double Radius; } Balls[] = {{Model(TEXT("head")) + FVector(0., 0., 6.), 10.}, {Model(TEXT("upperarm_l")), 6.}, {Model(TEXT("upperarm_r")), 6.}};
        FVector Aside = FVector::ZeroVector;
        for (int32 Pass = 0; Pass < 3; ++Pass)
            for (const auto& Ball : Balls)
            {
                FVector Way;
                const double Deep = NbInLeaf(*Room, S.Leaf, LeafT.InverseTransformPosition(Ball.At + Aside), Ball.Radius, &Way) + .2;
                if (Deep <= 0.) continue;
                Way = FVector::VectorPlaneProject(LeafT.TransformVectorNoScale(Way), Upright);         // on his feet, not up
                if (const double Level = Way.Size(); Level > .4) Aside += Way * (Deep / (Level * Level));
            }
        Aside = Aside.GetClampedToMaxSize(5.) * (1.f - NbRamp(T, S.Duration - .5f, S.Duration - .2f));
        if (!Aside.IsNearlyZero())
        {
            Pelvis += Aside;
            SetRoot();
        }
    }

    if (S.bTouch && ArmWeight > .001f)
    {
        const FNbHandRig& Rig = S.HandRig[0];
        Eases(Model(TEXT("upperarm_l")));
        NbHand(Rider, Rig, 0, Lay.On, Lay.Along, Lay.Looks, Pole, ArmWeight);
        const FTransform Hand = Rider->GetBoneTransformByName(TEXT("hand_l"), Space) * Rider->GetRelativeTransform();
        const FQuat Moved = Hand.GetRotation() * Rig.Rest.Inverse();
        if (S.Hold >= 0) S.Gap = float(FVector::Dist(Hand.GetLocation() + Moved.RotateVector(Rig.Long) * Rig.Reach * .9 + Moved.RotateVector(Rig.Inner) * 3.2, Lay.On));
        if (S.Hold >= 0 && Left == Next && T > H0.On + .06f) GNbTouch.Miss[S.Hold] = FMath::Max(GNbTouch.Miss[S.Hold], S.Gap);
    }
    else if (ArmWeight > .001f)
    {
        const FVector Shoulder = Model(TEXT("upperarm_l"));
        FVector Wrist = bOnDoor ? Grip + (Shoulder - Grip).GetSafeNormal() * 8.f : Grip;

        if (T < H0.On + .08f) Wrist += LeafT.TransformVectorNoScale(FVector(0.f, 1.f, 0.f)) * (2.5f * (1.f - NbRamp(T, H0.On - .05f, H0.On + .08f)));
        NbLimb(Rider, TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l"), Wrist, Pole, ArmWeight);
        if (S.Hold >= 0) S.Gap = float(FVector::Dist(Model(TEXT("hand_l")), Wrist));
    }

    const float RightWeight = S.IkArmR.At(T);
    if (RightWeight > .001f)
    {
        const float ToWheel = NbRamp(T, S.WheelFrom, S.WheelTo);
        const FVector Shoulder = Model(TEXT("upperarm_r"));
        FVector Low = Shoulder + Fwd * 22.f + Right * 5.f - Upright * 43.f;
        if (S.Tug > 0.f) Low = FMath::Lerp(Shoulder + Fwd * 20.f + Right * 9.f - Upright * 40.f, Shoulder + Fwd * 36.f + Right * 10.f - Upright * 22.f, NbRamp(T, S.RoofFrom, S.WheelFrom + .06f));
        const FVector Target = FMath::Lerp(FMath::Lerp(Low, S.Via, ToWheel), FMath::Lerp(S.Via, S.SeatHand[1], ToWheel), ToWheel);
        const FVector RightPole = FMath::Lerp(FVector(-.5f, -.45f, -.75f), FVector(-.4f, 1.f, -.25f), ToWheel).GetSafeNormal();
        NbLimb(Rider, TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r"), Target, RightPole, RightWeight);
    }

    {
        static const float CurlDeg[3] = {55.f, 62.f, 40.f};
        const float Curl[2] = {FMath::Clamp(S.CurlL.At(T), 0.f, 1.f), FMath::Clamp(S.CurlR.At(T), 0.f, 1.f)};
        for (int32 Hand = 0; Hand < 2; ++Hand)
        {
            if (Curl[Hand] < .01f) continue;
            const float* const From = NbGrasps[NbGraspAt(Left, S.bOut)].Bent;
            const float Hooked = Curl[Hand] * (Hand == 0 ? NbRamp(T, H0.On - .06f, H0.On + .08f) : 1.f);
            for (int32 I = 0; I < S.FingerNum[Hand]; ++I)
            {
                FTransform& Bone = Rider->BoneSpaceTransforms[S.Finger[Hand][I]];
                if (S.bTouch)       // from the hand at rest, for in the seat it is round the wheel already
                {
                    const int32 Joint = S.FingerJoint[Hand][I];
                    const float Deg = Hand == 0 ? FMath::Lerp(From[Joint], NbGrasps[NbGraspAt(Next, S.bOut)].Bent[Joint], Left == Next ? 0.f : Between) : Joint == 1 ? 34.f : 22.f;
                    Bone.SetRotation(FQuat::Slerp(Bone.GetRotation(), S.FingerRest[Hand][I] * FQuat(S.FingerAxis[Hand][I], FMath::DegreesToRadians(Deg)), Hooked).GetNormalized());
                    continue;
                }
                Bone.SetRotation((Bone.GetRotation() * FQuat(S.FingerAxis[Hand][I], FMath::DegreesToRadians(CurlDeg[S.FingerJoint[Hand][I]] * Curl[Hand]))).GetNormalized());
            }
        }
        Rider->MarkRefreshTransformDirty();
        if (S.bTouch && !S.bOut && Left == 0) NbThumb(Rider, LeafT.TransformPosition(S.Palms[0].On + FVector(-5.5, -1.8, 2.)), Curl[0] * NbRamp(T, H0.On, H0.On + .1f) * (1.f - NbRamp(Between, 0.f, .5f)));       // on the flap from outside
    }

    for (int32 Leg = 0; Leg < 2; ++Leg)
    {
        const float Sign = Leg == 0 ? -1.f : 1.f;
        const FVector OnStreet = (Fwd + Right * Sign * .16f).GetSafeNormal();

        const FVector InCar = S.KneesIn[Leg].GetSafeNormal();
        const FNbFoot& F = S.Foot[Leg];
        FVector Aim = FMath::Lerp(OnStreet, InCar, F.In1 > F.In0 ? NbRamp(T, F.In0, F.In0 + (F.In1 - F.In0) * .8f) : 0.f).GetSafeNormal();
        Aim = FMath::Lerp(Aim, S.SeatAim[Leg], NbRamp(T, S.Duration - .36f, S.Duration - .06f)).GetSafeNormal();
        if (!S.StoodAim[Leg].IsZero()) Aim = FMath::Lerp(RootRot.RotateVector(S.StoodAim[Leg]), Aim, NbRamp(T, 0.f, .3f)).GetSafeNormal();
        if (Room)
        {
            // Round the line from his hip to the ankle, as far as the knee has to go to be off the inside of the leaf.
            const FVector Hip = Model(NbLegNames[Leg][0]), Ray = Shoe[Leg].GetLocation() - Hip, Down = Ray.GetSafeNormal();
            const double Femur = S.Rig[Leg].Femur, Shin = S.Rig[Leg].Shin, Reach = FMath::Clamp(Ray.Size(), NbLegSpan(Femur, Shin, 146.), NbLegMost(S, Leg, T)), Along = (Femur * Femur + Reach * Reach - Shin * Shin) / (2. * Reach);
            const FVector Bend = FVector::VectorPlaneProject(Aim, Down).GetSafeNormal() * FMath::Sqrt(FMath::Max(0., Femur * Femur - Along * Along));
            const auto Turned = [&Down](double Deg, const FVector& V) { return FQuat(Down, FMath::DegreesToRadians(Deg)).RotateVector(V); };
            // The inner armrest stands out past the panel below the window.
            // Reserve that thickness while the shin swings over the sill.
            const auto Deep = [&](double Deg, FVector* OutWay)
            {
                const FVector Knee = LeafT.InverseTransformPosition(Hip + Down * Along + Turned(Deg, Bend));
                const double Armrest = bDeepTrim && Leg == 0 && Knee.Y < -6. ?
                    5.8 * NbRamp(float(Knee.Z), -37.f, -12.f) * (1.f - NbRamp(float(Knee.Z), 20.f, 35.f)) : 0.;
                return NbInLeaf(*Room, S.Leaf, Knee, 6. + Armrest, OutWay) + .2;
            };
            FVector Way;
            if (Deep(0., &Way) > 0.)
            {
                const double Sense = FVector::DotProduct(FVector::CrossProduct(Down, Bend), LeafT.TransformVectorNoScale(Way)) < 0. ? -1. : 1.;
                double Lo = 0., Hi = 40.;
                for (int32 Step = 0; Step < 10; ++Step)
                {
                    const double Mid = .5 * (Lo + Hi);
                    if (Deep(Sense * Mid, nullptr) > 0.) Lo = Mid; else Hi = Mid;
                }
                Aim = Turned(Sense * Hi, Aim);
            }
        }
        NbLeg(Rider, S.Rig[Leg], Leg, Shoe[Leg], Aim, LegWeight, NbLegMost(S, Leg, T));
        if (const FName Toes = Leg == 0 ? TEXT("ball_l") : TEXT("ball_r"); S.Street.bOn && Bent[Leg] > .01f && Rider->GetBoneIndex(Toes) != INDEX_NONE)
        {
            FTransform Bone = Rider->GetBoneTransformByName(Toes, Space);         // the heel comes up over them, and they stay on the ground
            Bone.SetRotation((RootRot.Inverse() * FQuat(About[Leg], FMath::DegreesToRadians(-Bent[Leg])) * RootRot * Bone.GetRotation()).GetNormalized());
            Rider->SetBoneTransformByName(Toes, Bone, Space);
        }
        if (S.bTouch && S.bStands[Leg] && T > F.First1 && T < F.In0)
        {
            // The ball of the foot against where it came down.
            const FTransform Foot = Rider->GetBoneTransformByName(NbLegNames[Leg][2], Space) * Rider->GetRelativeTransform();
            const FVector Off = Foot.GetLocation() + Foot.GetRotation().RotateVector(F.BallLocal) - Sunk(F, F.At(T)) - (Held.GetRotation() * Flat(F)).RotateVector(F.BallLocal);
            GNbTouch.Sole[Leg] = FMath::Max(GNbTouch.Sole[Leg], FMath::Abs(float(Rises(Off)) + .3f));
            GNbTouch.Slip = FMath::Max(GNbTouch.Slip, float((Off - High * Rises(Off)).Size()));
        }
        if (GPalmBoardFit != 0 && S.bTouch && F.Moving(T) < 0.f && (S.bOut || T > F.First1) && T < F.In0)
        {
            const FTransform Foot = Rider->GetBoneTransformByName(NbLegNames[Leg][2], Space) * Rider->GetRelativeTransform();
            const FVector Ball = Foot.TransformPosition(F.BallLocal), At = Car.ModelRoot->GetComponentTransform().TransformPosition(S.bRight ? FPalmDoorSide::Flip(Ball) : Ball);
            if (FHitResult Floor; Car.Surface(At, Floor))
            {
                const float Gap = float(FVector::DotProduct(At - Floor.ImpactPoint, Floor.ImpactNormal)) - .9f;       // from the joint down to the sole
                GNbTouch.Over = FMath::Max(GNbTouch.Over, Gap);
                GNbTouch.Under = FMath::Min(GNbTouch.Under, Gap);
            }
        }
    }

    S.Rig[0] = Grown[0];
    S.Rig[1] = Grown[1];
    if (S.bRight)
    {
        S.Halves.Turn(Rider->BoneSpaceTransforms, Rider->BoneSpaceTransforms);
        Rider->SetRelativeTransform(FPalmDoorSide::Root(Rider->GetRelativeTransform()));
        Rider->MarkRefreshTransformDirty();
    }
    Rider->RefreshBoneTransforms();
}

// He shut the right door and moves across to the wheel: leans over and takes hold of it, lifts himself over what is between the seats, and draws his feet after him, the near one first.
void FPalmBoardNewB::Slide(APalmVehicle& Car, float U)
{
    const FNbState& S = GNb;
    UPoseableMeshComponent* Rider = Car.Rider;
    const int32 Bones = Rider->BoneSpaceTransforms.Num();
    const FNbBody* Body = NbBodyOf(Car.PackRow);
    Car.SetDoorOpening(Car.DoorSide, 0.f);
    if (!Body || S.Beside.Bones.Num() != Bones || S.Wheel.Bones.Num() != Bones) return;
    U = FMath::Clamp(U, 0.f, 1.f);
    const FNbSat &A = S.Beside, &B = S.Wheel;
    // In he takes his time: a hand on the wheel, up over what is between the seats with the head down, and back into the seat with his weight. Out he hurries.
    const float Into = S.bOut ? NbRamp(U, .10f, .84f) : NbRamp(U, .14f, .86f), Over = S.bOut ? NbRamp(U, .14f, .72f) : NbRamp(U, .14f, .82f);
    const float Raised = S.bOut ? NbRamp(U, .06f, .30f) * (1.f - NbRamp(U, .50f, .76f)) : NbRamp(U, .10f, .34f) * (1.f - NbRamp(U, .60f, .82f)), Sinks = S.bOut ? 0.f : NbRamp(U, .74f, .86f) * (1.f - NbRamp(U, .88f, 1.f));
    for (int32 Bone = 0; Bone < Bones; ++Bone) Rider->BoneSpaceTransforms[Bone].Blend(A.Bones[Bone], B.Bones[Bone], Into);
    Rider->MarkRefreshTransformDirty();
    const FQuat Turned = FQuat(FVector::UpVector, FMath::DegreesToRadians(-10.f * Raised)) * FQuat::Slerp(A.Root.GetRotation(), B.Root.GetRotation(), Into);
    constexpr auto Space = EBoneSpaces::ComponentSpace;
    const FVector Hip = FMath::Lerp(A.Hip, B.Hip, Over) + FVector(8., 0., Body->Lift) * Raised + FVector(-1., 0., -2.) * Sinks;
    Rider->SetRelativeTransform(FTransform(Turned, Hip - Turned.RotateVector(Rider->GetBoneLocationByName(TEXT("pelvis"), Space))));

    // His head goes first and the hips after it; and as much further over, or deeper into the seat, as it takes to keep his cap off the roof. In he ducks no lower
    // than that takes: he can be seen in the windows all the way.
    const bool bSeen = S.bTouch && !S.bOut;
    const auto Turn = [&](const TCHAR* Name, const FQuat& By)
    {
        if (Rider->GetBoneIndex(Name) == INDEX_NONE) return;
        FTransform Bone = Rider->GetBoneTransformByName(Name, Space);
        Bone.SetRotation((Turned.Inverse() * By * Turned * Bone.GetRotation()).GetNormalized());
        Rider->SetBoneTransformByName(Name, Bone, Space);
    };
    FQuat Bent = FQuat(FVector::XAxisVector, FMath::Asin(FMath::Clamp((Hip.Y - FMath::Lerp(A.Hip.Y, B.Hip.Y, bSeen ? NbRamp(U, .04f, .62f) : NbRamp(U, 0.f, .48f))) / 62., -.8, .8))) * FQuat(FVector::YAxisVector, FMath::DegreesToRadians(Body->Bow * (bSeen ? .4f : 1.f) * Raised - 6.f * Sinks));
    Turn(TEXT("spine_01"), FQuat::Slerp(FQuat::Identity, Bent, .5));
    Turn(TEXT("spine_03"), FQuat::Slerp(FQuat::Identity, Bent, .5));
    const double Roof = FMath::Max3(double(Body->RoofZ) - 1.5 - NbCrown, A.Head.Z, B.Head.Z);
    for (int32 Pass = 0; Pass < 3; ++Pass)
    {
        const FTransform Root = Rider->GetRelativeTransform();
        const FVector Waist = Root.TransformPosition(Rider->GetBoneLocationByName(TEXT("spine_01"), Space)), Top = Root.TransformPosition(Rider->GetBoneLocationByName(TEXT("head"), Space)) - Waist;
        const double Above = Waist.Z + Top.Z - Roof, Low = FMath::Max(5., Top.Z - Above), Long = Top.SizeSquared() - Top.X * Top.X;
        if (Above <= .1) break;
        if (Pass == 2)
        {
            Rider->SetRelativeTransform(FTransform(Turned, Root.GetLocation() - FVector(0., 0., FMath::Min(Above, 12.))));      // the seat gives
            break;
        }
        const double Aside = FMath::Max(-Top.Y, FMath::Min(FMath::Sqrt(FMath::Max(0., Long - Low * Low)), Waist.Y + 40.));
        const FQuat More = FQuat::FindBetweenNormals(Top.GetSafeNormal(), FVector(Top.X, -Aside, FMath::Sqrt(FMath::Max(1., Long - Aside * Aside))).GetSafeNormal());
        Turn(TEXT("spine_01"), More);
        Bent = More * Bent;
    }
    Turn(TEXT("neck_01"), FQuat::Slerp(FQuat::Identity, Bent.Inverse(), .2));
    Turn(TEXT("head"), FQuat::Slerp(FQuat::Identity, Bent.Inverse(), .35));

    // Feet up over the hump, drawn back from the panel, and down on the other side.
    const float Hold = 1.f - NbRamp(U, .93f, 1.f);
    const float Steps[2] = {NbRamp(U, .08f, .50f), NbRamp(U, .44f, .88f)};
    for (int32 Leg = 0; Leg < 2; ++Leg)
    {
        const float Up = FMath::Sin(PI * Steps[Leg]);
        const FTransform &From = A.Shoe[Leg], &To = B.Shoe[Leg];
        FTransform Shoe(FQuat::Slerp(From.GetRotation(), To.GetRotation(), Steps[Leg]), FMath::Lerp(From.GetLocation(), To.GetLocation(), Steps[Leg]) + FVector(-24., 0., 24.) * Up);
        NbLeg(Rider, S.Rig[Leg], Leg, Shoe, FMath::Lerp(S.SeatAim[Leg], FVector(.45, 0., .9), Up).GetSafeNormal(), Hold);
    }

    // The left hand goes to the near side of the wheel, pulls, and on to its place; the right one lets go of the door, pushes off the seat he leaves and follows.
    const FVector Near = B.Hand[1] + FVector(-1., 2., 5.), Push = A.Hip + FVector(6., -4., 6.);
    const float LeftOut = NbRamp(U, .02f, .30f), LeftOn = S.bTouch ? NbRamp(U, .04f, .32f) : NbRamp(U, .46f, .78f), RightOut = NbRamp(U, .02f, .30f), RightOn = NbRamp(U, .52f, .90f);
    if (S.bTouch)
    {
        // Straight to its place on the far side of the rim, and shut round it: by that he pulls himself over.
        const USkeletalMesh* const Mesh = Cast<USkeletalMesh>(Rider->GetSkinnedAsset());
        const FNbHandRig& Rig = S.HandRig[0];
        const FTransform Grip = Mesh ? NbBoneIn(Mesh->GetRefSkeleton(), B.Bones, TEXT("hand_l"), B.Root) : FTransform(B.Hand[0]);
        const FQuat Held = Grip.GetRotation() * Rig.Rest.Inverse();
        const FVector Along = Held.RotateVector(Rig.Long), Looks = Held.RotateVector(Rig.Inner);
        NbHand(Rider, Rig, 0, Grip.GetLocation() + Along * Rig.Reach * .9 + Looks * 3.2 + FVector(-9., 0., 5.) * FMath::Sin(PI * LeftOn), Along, Looks, FVector(-.25, -.55, -1.), LeftOn * Hold);
        for (const FName Finger : NbFingerNames[0])
            if (const int32 Bone = Rider->GetBoneIndex(Finger); Bone != INDEX_NONE) Rider->BoneSpaceTransforms[Bone].SetRotation(FQuat::Slerp(Rider->BoneSpaceTransforms[Bone].GetRotation(), B.Bones[Bone].GetRotation(), LeftOn));
        Rider->MarkRefreshTransformDirty();
    }
    else NbLimb(Rider, TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l"), FMath::Lerp(FMath::Lerp(A.Hand[0], Near, LeftOut), B.Hand[0], LeftOn) + FVector(-6., 0., 4.) * FMath::Sin(PI * LeftOn), FVector(-.25, -.55, -1.), Hold);
    NbLimb(Rider, TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r"), FMath::Lerp(FMath::Lerp(A.Hand[1], Push, RightOut), B.Hand[1], RightOn) + FVector(-8., 0., 5.) * FMath::Sin(PI * RightOn), S.bTouch ? FMath::Lerp(NbElbowIn * FVector(1., -1., 1.), FVector(-.4, .7, -.5), NbRamp(U, .16f, .55f)) : FVector(-.4, .7, -.5), Hold);
    Rider->RefreshBoneTransforms();
}

void FPalmBoardNewB::Tail(APalmVehicle& Car, float U)
{
    UPoseableMeshComponent* Rider = Car.Rider;
    if (!Rider || Car.SeatedBones.Num() == 0 || Car.SeatedBones.Num() != Rider->BoneSpaceTransforms.Num()) return;
    Rider->BoneSpaceTransforms = Car.SeatedBones;
    Rider->MarkRefreshTransformDirty();
    if (U < 1.f)
    {
        const float Go = NbRamp(U, 0.f, 1.f);
        const FVector Shoulder = Rider->GetRelativeTransform().TransformPosition(Rider->GetBoneLocationByName(TEXT("upperarm_l"), EBoneSpaces::ComponentSpace));
        if (GNbTail.Rig.Reach > 0.f)
        {
            // Off the grip, back a little, and round the rim: the wrist from the one place to the other, and the hand turns with it.
            const FNbHandRig& Rig = GNbTail.Rig;
            const FTransform Wheel = Rider->GetBoneTransformByName(TEXT("hand_l"), EBoneSpaces::ComponentSpace) * Rider->GetRelativeTransform();
            const FQuat Held = NbFrame(GNbTail.Palm.Along, GNbTail.Palm.Looks) * NbFrame(Rig.Long, Rig.Inner).Inverse() * Rig.Rest, Now = FQuat::Slerp(Held, Wheel.GetRotation(), Go).GetNormalized();
            const FVector Along = (Now * Rig.Rest.Inverse()).RotateVector(Rig.Long), Looks = (Now * Rig.Rest.Inverse()).RotateVector(Rig.Inner);
            const FVector Wrist = FMath::Lerp(GNbTail.Palm.On - GNbTail.Palm.Along * Rig.Reach * .9 - GNbTail.Palm.Looks * 3.2, Wheel.GetLocation(), Go) + FVector(-5., 0., 3.) * FMath::Sin(Go * PI);
            NbHand(Rider, Rig, 0, Wrist + Along * Rig.Reach * .9 + Looks * 3.2, Along, Looks, FMath::Lerp(GNbTail.Pole, FVector(-.3, .15, -1.), Go), 1.f - NbRamp(U, .8f, 1.f));
        }
        else
        {
        const FVector OnPull = GNbTail.From + (Shoulder - GNbTail.From).GetSafeNormal() * 8.f;
        NbLimb(Rider, TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l"), FMath::Lerp(OnPull, GNbTail.To, Go),
            FMath::Lerp(GNbTail.Pole, FVector(-.4f, -1.f, -.25f), Go).GetSafeNormal(), 1.f - NbRamp(U, .7f, 1.f));
        }
    }
    Rider->RefreshBoneTransforms();
}

void FPalmBoardNewB::Stoop(APalmVehicle& Car)
{
    UPoseableMeshComponent* const Rider = Car.Rider;
    const USkeletalMesh* const Mesh = Rider ? Cast<USkeletalMesh>(Rider->GetSkinnedAsset()) : nullptr;
    const FNbBody* const Body = NbBodyOf(Car.PackRow);
    const UStaticMeshComponent* const Leaf = DoorAt(Car, Car.DoorSide);
    if (GPalmBoardNew != 2 || GPalmBoardTouch == 0 || Car.Kind != EPalmVehicleKind::Car || !Mesh || !Body || !Leaf || !Leaf->GetStaticMesh() || Car.SeatedBones.Num() != Mesh->GetRefSkeleton().GetNum()) return;
    const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
    const auto Now = [Rider](FName Name) { return Rider->GetBoneTransformByName(Name, EBoneSpaces::ComponentSpace) * Rider->GetRelativeTransform(); };
    const FVector Head = Now(TEXT("head")).GetLocation();
    const double Under = FMath::Max(double(Body->RoofZ) - 1.5 - NbCrown - FMath::Max(0., Head.X - Body->RoofX) * Body->RoofSlope, NbBoneIn(Ref, Car.SeatedBones, TEXT("head"), Car.BoardingSeat).GetLocation().Z);
    const FVector Hinge = Leaf->GetRelativeLocation();
    const double Rear = Hinge.X - Leaf->GetStaticMesh()->GetBoundingBox().Max.X - 20.;
    const double Clear = FMath::Max(0., FMath::Max3(FMath::Abs(Head.Y) - FMath::Abs(Hinge.Y) + 6., Rear - Head.X, Head.X - Hinge.X - 10.));         // he rises again as his head comes clear of the doorway
    const double Lower = FMath::Min(Head.Z - Under - Clear * (1. + Clear / 30.), 24.);
    FNbLegRig Rig[2];
    if (Lower < .05 || !NbRigLeg(Ref, 0, Rig[0]) || !NbRigLeg(Ref, 1, Rig[1])) return;
    FTransform Root = Rider->GetRelativeTransform(), Shoe[2];
    FVector Aim[2];
    for (int32 Leg = 0; Leg < 2; ++Leg)
    {
        Shoe[Leg] = Now(NbLegNames[Leg][2]);
        Aim[Leg] = (Now(NbLegNames[Leg][1]).GetLocation() - (Now(NbLegNames[Leg][0]).GetLocation() + Shoe[Leg].GetLocation()) * .5 + Root.TransformVectorNoScale(FVector::YAxisVector)).GetSafeNormal();
    }
    Root.AddToTranslation(FVector(0., 0., -Lower));
    Rider->SetRelativeTransform(Root);
    for (int32 Leg = 0; Leg < 2; ++Leg) NbLeg(Rider, Rig[Leg], Leg, Shoe[Leg], Aim[Leg], 1.f);
    Rider->RefreshBoneTransforms();
}

// The other hand on the frame from inside, by somebody who gets out with his back to the car: flat against it, the fingers up and over.
static const FNbGrasp NbGraspOver = {FVector(.25, .35, .9), FVector(0., 1., -.35), {-12.f, -24.f, -14.f}};
static bool NbBackToCar(const FTransform& Door, float Side) { return Door.TransformVectorNoScale(FVector::YAxisVector).Y * Side > .5; }

void FPalmBoardNewB::Guest(UPoseableMeshComponent& Body, const FTransform& Door, const TArray<FTransform>& Stood, const FTransform& Seat, const TArray<FTransform>& Sat, float In)
{
    const APalmVehicle* const Car = Cast<APalmVehicle>(Body.GetOwner());
    const USkeletalMesh* const Mesh = Cast<USkeletalMesh>(Body.GetSkinnedAsset());
    const FNbBody* const Shape = Car ? NbBodyOf(Car->PackRow) : nullptr;
    const float Side = Door.GetLocation().Y < 0. ? -1.f : 1.f;
    const UStaticMeshComponent* const Leaf = Car ? DoorAt(*Car, Side) : nullptr;
    if (GPalmBoardGuest == 0 || !Mesh || !Shape || !Leaf || Door.GetLocation().Y * Seat.GetLocation().Y < 0.) return;       // across to the other seat it stays the plain blend
    const float Open = NbAjar(*Leaf) * 66.f;
    if (In <= 0.f || (In >= 1.f && Open < 1.f)) return;
    const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
    if (Stood.Num() != Ref.GetNum() || Sat.Num() != Ref.GetNum()) return;
    const auto Now = [&Body](FName Name) { return Body.GetRelativeTransform().TransformPosition(Body.GetBoneLocationByName(Name, EBoneSpaces::ComponentSpace)); };

    // The leg by the seat goes first, the one by the street stays on the ground until his weight is inside.
    FNbLegRig Rig[2];
    const float On = NbRamp(In, 0.f, .05f) * (1.f - NbRamp(In, .96f, 1.f));
    if (On > 0.f && NbRigLeg(Ref, 0, Rig[0]) && NbRigLeg(Ref, 1, Rig[1]))
    {
        const FPalmCabinRow& Cabin = PalmVehicleCabin::FindCabin(Shape->Key);
        const double OverSill = double(Cabin.FloorZ) + Cabin.SillRise + 14.5, SillY = FMath::Abs(Leaf->GetRelativeLocation().Y) - 6.;
        const int32 First = Side < 0.f ? 1 : 0;
        FTransform Shoe[2];
        FVector Aim[2];
        double Lower = 0.;
        for (int32 Leg = 0; Leg < 2; ++Leg)
        {
            const FTransform Street = NbBoneIn(Ref, Stood, NbLegNames[Leg][2], Door), Inside = NbBoneIn(Ref, Sat, NbLegNames[Leg][2], Seat);
            const float From = Leg == First ? .05f : .42f, To = Leg == First ? .52f : .94f, U = NbRamp(In, From, To), Turns = NbRamp(In, FMath::Lerp(From, To, .4f), To);      // the toes turn ahead inside, clear of the open leaf
            const FVector A = Street.GetLocation(), B = Inside.GetLocation();
            const double Cross = FMath::Clamp((FMath::Abs(A.Y) - SillY) / FMath::Max(1., FMath::Abs(A.Y) - FMath::Abs(B.Y)), .2, .8);
            const double Rise = FMath::Max(5., (OverSill - FMath::Lerp(A.Z, B.Z, Cross)) / (4. * Cross * (1. - Cross)));
            Shoe[Leg] = FTransform(FQuat::Slerp(Street.GetRotation(), Inside.GetRotation(), Turns), FVector(FMath::Lerp(A.X, B.X, U), FMath::Lerp(A.Y, B.Y, U), FMath::Lerp(A.Z, B.Z, U) + Rise * 4. * U * (1. - U)));
            const FVector SatHip = NbBoneIn(Ref, Sat, NbLegNames[Leg][0], Seat).GetLocation(), SatKnee = NbBoneIn(Ref, Sat, NbLegNames[Leg][1], Seat).GetLocation();
            Aim[Leg] = FMath::Lerp(Door.TransformVectorNoScale(FVector::YAxisVector), (SatKnee - (SatHip + B) * .5).GetSafeNormal(), NbRamp(U, .3f, .9f)).GetSafeNormal();
            const FVector Hip = Now(NbLegNames[Leg][0]);
            const double Most = NbLegMost(Rig[Leg]);
            Lower = FMath::Max(Lower, (Hip.Z - Shoe[Leg].GetLocation().Z - FMath::Sqrt(FMath::Max(0., Most * Most - FVector::DistSquared2D(Hip, Shoe[Leg].GetLocation())))) * (1. - U));
        }
        FTransform Root = Body.GetRelativeTransform();
        Root.AddToTranslation(FVector(0., 0., -FMath::Clamp(Lower, 0., 16.) * On));
        Body.SetRelativeTransform(Root);
        for (int32 Leg = 0; Leg < 2; ++Leg) NbLeg(&Body, Rig[Leg], Leg, Shoe[Leg], Aim[Leg], On);
    }

    // The hand by the hinge: up the window frame while it is near enough, then on the grip as soon as the leaf has come near enough, and off it before it is shut.
    const FTransform LeafT = Side < 0.f ? Leaf->GetRelativeTransform() : FPalmDoorSide::Leaf(Leaf->GetRelativeTransform());
    const FVector Over(1., Side < 0.f ? 1. : -1., 1.);
    for (const int32 Place : {2, 3})
    {
        const bool bOther = Place == 2 && NbBackToCar(Door, Side);
        const int32 Hand = (Side < 0.f) != bOther ? 0 : 1;
        const FName Arm[3] = {Hand == 0 ? TEXT("upperarm_l") : TEXT("upperarm_r"), Hand == 0 ? TEXT("lowerarm_l") : TEXT("lowerarm_r"), Hand == 0 ? TEXT("hand_l") : TEXT("hand_r")};
        FNbHandRig Holds;
        FVector Curl;
        if (!NbRigHand(Ref, Hand, Holds, Curl) || Body.GetBoneIndex(Arm[0]) == INDEX_NONE || Body.GetBoneIndex(Arm[1]) == INDEX_NONE) continue;
        const FNbGrasp& Grasp = bOther ? NbGraspOver : NbGrasps[Place];
        const FVector At = Over * LeafT.TransformPosition(Shape->Touch[Place]), Along = Over * LeafT.TransformVectorNoScale(Grasp.Along), Looks = Over * LeafT.TransformVectorNoScale(Grasp.Looks);
        const double Far = FVector::Dist(Now(Arm[0]), At - Along.GetSafeNormal() * Holds.Reach * .9), Long = FVector::Dist(Now(Arm[0]), Now(Arm[1])) + FVector::Dist(Now(Arm[1]), Now(Arm[2]));
        const float Near = 1.f - NbRamp(float(Far / FMath::Max(1., Long)), 1.f, 1.3f);
        const float Weight = Near * (Place == 2 ? NbRamp(In, .02f, .14f) * (1.f - NbRamp(In, .50f, .70f)) : NbRamp(In, .80f, .97f) * NbRamp(Open, 1.f, 22.f));
        if (Weight < .01f) continue;
        NbHand(&Body, Holds, Hand, At, Along, Looks, Over * (bOther ? FVector(-.4, 0., -1.) : Place == 2 ? FVector(-.35, -.8, -.7) : FMath::Lerp(NbElbowIn, FVector(-.3, -.6, -1.), NbRamp(Open, 4.f, 30.f))), Weight);
        for (int32 J = 0; J < 12; ++J)
        {
            const int32 Bone = Body.GetBoneIndex(NbFingerNames[Hand][J]);
            if (Bone == INDEX_NONE) continue;
            const FVector Axis = NbBoneIn(Ref, Ref.GetRefBonePose(), NbFingerNames[Hand][J]).GetRotation().UnrotateVector(Curl);
            FTransform& Joint = Body.BoneSpaceTransforms[Bone];
            Joint.SetRotation(FQuat::Slerp(Joint.GetRotation(), Ref.GetRefBonePose()[Bone].GetRotation() * FQuat(Axis, FMath::DegreesToRadians(Grasp.Bent[J % 3])), Weight).GetNormalized());
        }
        Body.MarkRefreshTransformDirty();
    }
    Body.RefreshBoneTransforms();
}

void FPalmBoardNewB::GuestFit(UPoseableMeshComponent& Body, const FTransform& Door, const TArray<FTransform>& Stood, bool bOut)
{
    const APalmVehicle* const Car = Cast<APalmVehicle>(Body.GetOwner());
    const USkeletalMesh* const Mesh = Cast<USkeletalMesh>(Body.GetSkinnedAsset());
    const FNbBody* const Shape = Car ? NbBodyOf(Car->PackRow) : nullptr;
    const float Side = Door.GetLocation().Y < 0. ? -1.f : 1.f;
    const UStaticMeshComponent* const Leaf = Car ? DoorAt(*Car, Side) : nullptr;
    const int32 Street = Side < 0.f ? 0 : 1, Hand = NbBackToCar(Door, Side) ? 1 - Street : Street;
    FNbHandRig Holds;
    FVector Curl;
    if (GPalmBoardGuest == 0 || !Mesh || !Shape || !Leaf || Stood.Num() != Mesh->GetRefSkeleton().GetNum() || !NbRigHand(Mesh->GetRefSkeleton(), Hand, Holds, Curl)) return;
    const auto Now = [&Body](FName Name) { return Body.GetBoneTransformByName(Name, EBoneSpaces::ComponentSpace) * Body.GetRelativeTransform(); };
    const FTransform Wrist = Now(Hand == 0 ? TEXT("hand_l") : TEXT("hand_r")), LeafT = Side < 0.f ? Leaf->GetRelativeTransform() : FPalmDoorSide::Leaf(Leaf->GetRelativeTransform());
    const FQuat Turned = Wrist.GetRotation() * Holds.Rest.Inverse();
    const FVector Palm = Wrist.GetLocation() + Turned.RotateVector(Holds.Long) * Holds.Reach * .9 + Turned.RotateVector(Holds.Inner) * 3.2;
    const FVector Off = Now(NbLegNames[Street][2]).GetLocation() - NbBoneIn(Mesh->GetRefSkeleton(), Stood, NbLegNames[Street][2], Door).GetLocation();
    UE_LOG(LogTemp, Display, TEXT("PALM_GUESTDOOR id=%s body=%s side=%s out=%d door=%.0f frame=%.1f sole=%.1f slip=%.1f"), *Car->ModelId, Shape->Key, Side < 0.f ? TEXT("L") : TEXT("R"), bOut ? 1 : 0, NbAjar(*Leaf) * 66.f,
        FVector::Dist(Palm, FVector(1., Side < 0.f ? 1. : -1., 1.) * LeafT.TransformPosition(Shape->Touch[2])), Off.Z, Off.Size2D());
}

void FPalmBoardNewB::Fit(APalmVehicle& Car, bool bNew)
{
    const float T = Car.BoardingTime;
    UPoseableMeshComponent* const Rider = Car.Rider;
    const UStaticMeshComponent* Door = DoorAt(Car, Car.DoorSide);
    const FNbBody* Body = NbBodyOf(Car.PackRow);
    const bool bRight = Car.DoorSide > 0.f;
    if (GPalmBoardFit == 0 || !Body || !Rider || !Door || !Door->GetStaticMesh() || (bRight && !FPalmDoorSide::On())) return;
    if (GNbFit.Car.Get() != &Car || T < GNbFit.LastT) { GNbFit = FNbFit(); GNbFit.Car = &Car; }          // the hands and soles begin anew with the plan
    FNbFit& Worst = GNbFit;
    const FTransform Root = Rider->GetRelativeTransform(), LeafT = LeafNow(Car);
    const FBox Box = bRight ? FPalmDoorSide::Leaf(Door->GetStaticMesh()->GetBoundingBox()) : Door->GetStaticMesh()->GetBoundingBox();
    const auto P = [&](const TCHAR* Name)           // at the right door in the mirror, like the leaf
    {
        FString Bone = Name;
        if (bRight && Bone.EndsWith(TEXT("_l"))) Bone = Bone.LeftChop(2) + TEXT("_r");
        else if (bRight && Bone.EndsWith(TEXT("_r"))) Bone = Bone.LeftChop(2) + TEXT("_l");
        const FVector At = Root.TransformPosition(Rider->GetBoneLocationByName(FName(*Bone), EBoneSpaces::ComponentSpace));
        return bRight ? FPalmDoorSide::Flip(At) : At;
    };
    const FVector Head = P(TEXT("head")) + FVector(0., 0., 6.), Thighs[2] = {P(TEXT("thigh_l")), P(TEXT("thigh_r"))}, Knees[2] = {P(TEXT("calf_l")), P(TEXT("calf_r"))}, Feet[2] = {P(TEXT("foot_l")), P(TEXT("foot_r"))};
    struct FBall { const TCHAR* Name; FVector At; float Radius; };
    const FBall Balls[] = {{TEXT("hip"), P(TEXT("pelvis")), 14.f}, {TEXT("chest"), P(TEXT("spine_03")), 13.f}, {TEXT("head"), Head, 10.f}, {TEXT("shoulder_l"), P(TEXT("upperarm_l")), 6.f}, {TEXT("shoulder_r"), P(TEXT("upperarm_r")), 6.f},
        {TEXT("thigh_l"), (Thighs[0] + Knees[0]) * .5, 8.f}, {TEXT("thigh_r"), (Thighs[1] + Knees[1]) * .5, 8.f}, {TEXT("knee_l"), Knees[0], 6.f}, {TEXT("knee_r"), Knees[1], 6.f},
        {TEXT("shin_l"), (Knees[0] + Feet[0]) * .5, 5.f}, {TEXT("shin_r"), (Knees[1] + Feet[1]) * .5, 5.f}, {TEXT("foot_l"), Feet[0], 4.f}, {TEXT("foot_r"), Feet[1], 4.f}, {TEXT("hand_r"), P(TEXT("hand_r")), 3.5f}};
    const float Open = FMath::Abs(float(FRotator::NormalizeAxis(LeafT.Rotator().Yaw - 180.)));
    for (const FBall& Ball : Balls)
    {
        const FVector L = LeafT.InverseTransformPosition(Ball.At);
        if (Open < 2.f && L.Z <= Body->Belt) continue;        // shut, it is a wall of the cabin like the others
        const float Deep = float(NbInLeaf(*Body, Box, L, Ball.Radius));
        if (Deep > Worst.Leaf) { Worst.Leaf = Deep; Worst.Where = Ball.Name; Worst.LeafAt = Open; }
    }
    const FVector Hinge = LeafT.GetLocation();
    const double Side = -Hinge.Y;
    const auto InDoorway = [&](const FVector& At, double Out, double Deep) { return -At.Y < Side - Out && -At.Y > Side - Deep && At.X < Hinge.X && At.X > Hinge.X - Box.Max.X; };
    if (InDoorway(Head, 14., 36.))
        Worst.Roof = FMath::Min(Worst.Roof, float(Body->RoofZ - FMath::Max(0., Head.X - Body->RoofX) * Body->RoofSlope - Head.Z) - 10.f);
    const FPalmCabinRow& Cabin = PalmVehicleCabin::FindCabin(Body->Key);
    for (const FVector& Foot : Feet)
        if (InDoorway(Foot, 2., 16.)) Worst.Sill = FMath::Min(Worst.Sill, float(Foot.Z) - Cabin.FloorZ - Cabin.SillRise - 8.5f);
    if (bNew && GNb.Hold >= 0) Worst.Hand = FMath::Max(Worst.Hand, GNb.Gap);
    const float LastT = Worst.LastT;
    Worst.LastT = T;
    if (T < Car.BoardingDuration - .02f || LastT >= Car.BoardingDuration - .02f) return;
    FString Bad;
    const auto Fails = [&Bad](bool bFails, const TCHAR* What) { if (bFails) Bad += Bad.IsEmpty() ? What : *(FString(TEXT(",")) + What); };
    Fails(Worst.Leaf > 1.f, TEXT("leaf"));
    Fails(Worst.Roof < 1.f, TEXT("roof"));
    Fails(Worst.Sill < 1.f, TEXT("sill"));
    Fails(bNew && NbTilts() && (GNbTouch.Over > 1.5f || GNbTouch.Under < -1.5f), TEXT("ground"));
    UE_LOG(LogTemp, Display, TEXT("PALM_BOARD_FIT id=%s body=%s out=%d new=%d s=%.2f leaf=%.1f:%s@%.0f roof=%.1f sill=%.1f hand=%.1f side=%s tilt=%.1f ground=%.1f/%.1f bad=%s"), *Car.ModelId, Body->Key, Car.BoardingPhase == APalmVehicle::EBoardingPhase::Exit ? 1 : 0, bNew ? 1 : 0, Car.BoardingDuration,
        Worst.Leaf, Worst.Where, Worst.LeafAt, Worst.Roof, Worst.Sill, Worst.Hand, bRight ? TEXT("R") : TEXT("L"), NbLeans(Car.ModelRoot->GetUpVector().Z), bNew ? GNbTouch.Over : 0.f, bNew ? GNbTouch.Under : 0.f, Bad.IsEmpty() ? TEXT("-") : *Bad);
    if (bNew && GPalmBoardTouch != 0)
        UE_LOG(LogTemp, Display, TEXT("PALM_DOORHANDS id=%s body=%s side=%s out=%d handle=%.1f corner=%.1f frame=%.1f pull=%.1f sole_l=%.1f sole_r=%.1f slip=%.1f"), *Car.ModelId, Body->Key, bRight ? TEXT("R") : TEXT("L"),
            Car.BoardingPhase == APalmVehicle::EBoardingPhase::Exit ? 1 : 0, GNbTouch.Miss[0], GNbTouch.Miss[1], GNbTouch.Miss[2], GNbTouch.Miss[3], GNbTouch.Sole[0], GNbTouch.Sole[1], GNbTouch.Slip);
}

void FPalmBoardNewB::Measure(APalmVehicle& Car, float T, const TCHAR* Route)
{
    UPoseableMeshComponent* Rider = Car.Rider;
    const UStaticMeshComponent* Leaf = Car.LeftDoor;
    if (!Rider || !Leaf) return;
    const FTransform Root = Rider->GetRelativeTransform();
    const FTransform LeafT = Leaf->GetRelativeTransform();
    const float DoorDeg = float(FRotator::NormalizeAxis(Leaf->GetRelativeRotation().Yaw - 180.));
    const auto P = [&](const TCHAR* Name)
    {
        return Rider->GetBoneIndex(Name) == INDEX_NONE ? FVector(0., 0., -999.) : Root.TransformPosition(Rider->GetBoneLocationByName(Name, EBoneSpaces::ComponentSpace));
    };
    const FVector Pel = P(TEXT("pelvis")), Chest = P(TEXT("spine_03")), Head = P(TEXT("head")), HL = P(TEXT("hand_l")), HR = P(TEXT("hand_r")),
        FL = P(TEXT("foot_l")), FR = P(TEXT("foot_r")), BL = P(TEXT("ball_l")), BR = P(TEXT("ball_r")), KL = P(TEXT("calf_l")), KR = P(TEXT("calf_r")),
        TL = P(TEXT("thigh_l")), TR = P(TEXT("thigh_r")), SL = P(TEXT("upperarm_l")), SR = P(TEXT("upperarm_r")), EL = P(TEXT("lowerarm_l")), ER = P(TEXT("lowerarm_r"));

    const auto Depth = [&LeafT](const FVector& C, float R)
    {
        if (C.Z < -900.) return -999.f;
        const FVector L = LeafT.InverseTransformPosition(C);
        float Best = -999.f;
        const auto Slab = [&](float X0, float X1, float Y0, float Y1, float Z0, float Z1)
        {
            const float DX = FMath::Max3(X0 - float(L.X), 0.f, float(L.X) - X1), DY = FMath::Max3(Y0 - float(L.Y), 0.f, float(L.Y) - Y1), DZ = FMath::Max3(Z0 - float(C.Z), 0.f, float(C.Z) - Z1);
            float Signed;
            if (DX > 0.f || DY > 0.f || DZ > 0.f) Signed = FMath::Sqrt(DX * DX + DY * DY + DZ * DZ);
            else Signed = -FMath::Min3(FMath::Min(float(L.X) - X0, X1 - float(L.X)), FMath::Min(float(L.Y) - Y0, Y1 - float(L.Y)), FMath::Min(float(C.Z) - Z0, Z1 - float(C.Z)));
            Best = FMath::Max(Best, R - Signed);
        };
        Slab(-2.8f, 137.f, -15.f, 2.2f, 26.9f, 89.7f);
        const float Centre = -3.f - (FMath::Clamp(float(C.Z), 89.7f, 124.2f) - 89.7f) * .70f;
        Slab(7.f, 137.f, Centre - 2.5f, Centre + 2.5f, 89.7f, 124.2f);
        return Best;
    };
    struct FBall { const TCHAR* Name; FVector At; float Radius; };
    const bool bHandOnDoor = GNb.Car.Get() == &Car && GNb.Hold >= 0;
    const FBall Balls[] = {
        {TEXT("pelvis"), Pel, 15.f}, {TEXT("chest"), Chest, 14.f}, {TEXT("head"), Head + FVector(0, 0, 6), 10.f},
        {TEXT("thigh_l"), (TL + KL) * .5, 8.5f}, {TEXT("thigh_r"), (TR + KR) * .5, 8.5f}, {TEXT("knee_l"), KL, 6.5f}, {TEXT("knee_r"), KR, 6.5f},
        {TEXT("shin_l"), (KL + FL) * .5, 5.5f}, {TEXT("shin_r"), (KR + FR) * .5, 5.5f}, {TEXT("foot_l"), FL, 4.5f}, {TEXT("foot_r"), FR, 4.5f},
        {TEXT("shoulder_l"), SL, 6.f}, {TEXT("shoulder_r"), SR, 6.f}, {TEXT("elbow_l"), EL, 4.5f}, {TEXT("elbow_r"), ER, 4.5f},
        {TEXT("hand_l"), HL, bHandOnDoor ? -50.f : 4.f}, {TEXT("hand_r"), HR, 4.f}};
    float Deep = -999.f;
    const TCHAR* DeepName = TEXT("-");
    for (const FBall& B : Balls)
    {
        if (B.Radius < 0.f) continue;
        const float D = Depth(B.At, B.Radius);
        if (D > Deep) { Deep = D; DeepName = B.Name; }
    }

    float Roof = 99.f;
    if (FMath::Abs(Head.Y) < 96. && Head.X > -74. && Head.X < 54.)
        Roof = (FMath::Abs(Head.Y) >= 59.5 ? NbOpeningTop(float(Head.X)) : 125.1f) - float(Head.Z) - 11.f;

    float Sill = 99.f;
    for (const FVector& Ankle : {FL, FR})
        if (FMath::Abs(Ankle.Y) > 69. && FMath::Abs(Ankle.Y) < 85. && Ankle.X > -66. && Ankle.X < 54.) Sill = FMath::Min(Sill, float(Ankle.Z) - 33.8f - 9.f);

    const FVector RimCentre(21.62, -34.6, 83.53), RimAxis(-.9072, 0., .4207);
    float Wheel = 99.f;
    const FBall Near[] = {{TEXT("knee_l"), KL, 6.5f}, {TEXT("knee_r"), KR, 6.5f}, {TEXT("thigh_l"), (TL + KL) * .5, 8.5f}, {TEXT("thigh_r"), (TR + KR) * .5, 8.5f},
        {TEXT("thigh_l2"), TL * .25 + KL * .75, 7.5f}, {TEXT("thigh_r2"), TR * .25 + KR * .75, 7.5f}, {TEXT("chest"), Chest, 13.f}};
    for (const FBall& B : Near)
    {
        const FVector Rel = B.At - RimCentre;
        const double Off = FVector::DotProduct(Rel, RimAxis);
        const double InPlane = (Rel - RimAxis * Off).Size() - 19.31;
        Wheel = FMath::Min(Wheel, float(FMath::Sqrt(InPlane * InPlane + Off * Off)) - 1.74f - B.Radius);
    }
    const float HandleGap = float(FVector::Dist(HL, LeafT.TransformPosition(FVector(126.69, 1.42, 24.44))));
    const bool bNew = GNb.Car.Get() == &Car && GNb.bPlanned;
    UE_LOG(LogTemp, Display, TEXT("PALM_BNB TICK route=%s t=%.4f door=%.2f yaw=%.1f pel=%.2f,%.2f,%.2f chest=%.1f,%.1f,%.1f head=%.1f,%.1f,%.1f hl=%.2f,%.2f,%.2f hr=%.2f,%.2f,%.2f fl=%.2f,%.2f,%.2f fr=%.2f,%.2f,%.2f bl=%.2f,%.2f,%.2f br=%.2f,%.2f,%.2f kl=%.1f,%.1f,%.1f kr=%.1f,%.1f,%.1f pen=%.1f:%s roof=%.1f sill=%.1f wheel=%.1f handle=%.1f hold=%d gap=%.1f lean=%.1f drop=%.1f deficit=%.1f stands=%d%d"),
        Route, T, DoorDeg, float(Root.Rotator().Yaw) + 90.f, Pel.X, Pel.Y, Pel.Z, Chest.X, Chest.Y, Chest.Z, Head.X, Head.Y, Head.Z, HL.X, HL.Y, HL.Z, HR.X, HR.Y, HR.Z,
        FL.X, FL.Y, FL.Z, FR.X, FR.Y, FR.Z, BL.X, BL.Y, BL.Z, BR.X, BR.Y, BR.Z, KL.X, KL.Y, KL.Z, KR.X, KR.Y, KR.Z, Deep, DeepName, Roof, Sill, Wheel, HandleGap,
        bNew ? GNb.Hold : -1, bNew ? GNb.Gap : 0.f, bNew ? GNb.Lean : 0.f, bNew ? GNb.Drop : 0.f, bNew ? GNb.Deficit : 0.f,
        bNew && GNb.bStands[0] ? 1 : 0, bNew && GNb.bStands[1] ? 1 : 0);

    const USkeletalMesh* Mesh = Cast<USkeletalMesh>(Rider->GetSkinnedAsset());
    const int32 Num = Rider->BoneSpaceTransforms.Num();
    if (!Mesh || Num == 0 || Mesh->GetRefSkeleton().GetNum() != Num) return;
    const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
    TArray<FTransform> Now, Was;
    Now.SetNumUninitialized(Num);
    Was.SetNumUninitialized(Num);
    int32 WorstBone = 0, WorstLink = INDEX_NONE;
    double WorstOff = -1., WorstLinkOff = -1.;
    const int32 PelvisJoint = Ref.FindBoneIndex(TEXT("pelvis"));
    for (int32 I = 0; I < Num; ++I)
    {
        const int32 Parent = Ref.GetParentIndex(I);
        Now[I] = Parent == INDEX_NONE ? Rider->BoneSpaceTransforms[I] : Rider->BoneSpaceTransforms[I] * Now[Parent];
        Was[I] = Parent == INDEX_NONE ? Ref.GetRefBonePose()[I] : Ref.GetRefBonePose()[I] * Was[Parent];
        const FVector Sc = Rider->BoneSpaceTransforms[I].GetScale3D();
        const double Off = FMath::Max3(FMath::Abs(Sc.X - 1.), FMath::Abs(Sc.Y - 1.), FMath::Abs(Sc.Z - 1.));
        if (Off > WorstOff) { WorstOff = Off; WorstBone = I; }

        if (PelvisJoint != INDEX_NONE && I != PelvisJoint && Ref.BoneIsChildOf(I, PelvisJoint))
        {
            const double Own = Ref.GetRefBonePose()[I].GetTranslation().Size();
            const double LinkOff = Own > .5 ? FMath::Abs(Rider->BoneSpaceTransforms[I].GetTranslation().Size() / Own - 1.) : 0.;
            if (LinkOff > WorstLinkOff) { WorstLinkOff = LinkOff; WorstLink = I; }
        }
    }
    FString Line;
    const auto Link = [&](const TCHAR* Name, int32 A, int32 B)
    {
        if (A == INDEX_NONE || B == INDEX_NONE) return;
        Line += FString::Printf(TEXT(" %s=%.3f/%.3f"), Name, FVector::Dist(Now[A].GetLocation(), Now[B].GetLocation()), FVector::Dist(Was[A].GetLocation(), Was[B].GetLocation()));
    };
    const auto Bone = [&Ref](FName Name) { return Ref.FindBoneIndex(Name); };
    static const TCHAR* const LinkNames[][3] = {
        {TEXT("thigh_l"), TEXT("thigh_l"), TEXT("calf_l")}, {TEXT("calf_l"), TEXT("calf_l"), TEXT("foot_l")}, {TEXT("foot_l"), TEXT("foot_l"), TEXT("ball_l")},
        {TEXT("thigh_r"), TEXT("thigh_r"), TEXT("calf_r")}, {TEXT("calf_r"), TEXT("calf_r"), TEXT("foot_r")}, {TEXT("foot_r"), TEXT("foot_r"), TEXT("ball_r")},
        {TEXT("hip_l"), TEXT("pelvis"), TEXT("thigh_l")}, {TEXT("hip_r"), TEXT("pelvis"), TEXT("thigh_r")},
        {TEXT("clavicle_l"), TEXT("clavicle_l"), TEXT("upperarm_l")}, {TEXT("upperarm_l"), TEXT("upperarm_l"), TEXT("lowerarm_l")}, {TEXT("lowerarm_l"), TEXT("lowerarm_l"), TEXT("hand_l")},
        {TEXT("clavicle_r"), TEXT("clavicle_r"), TEXT("upperarm_r")}, {TEXT("upperarm_r"), TEXT("upperarm_r"), TEXT("lowerarm_r")}, {TEXT("lowerarm_r"), TEXT("lowerarm_r"), TEXT("hand_r")}};
    for (const auto& L : LinkNames) Link(L[0], Bone(L[1]), Bone(L[2]));

    {
        TArray<int32, TInlineAllocator<12>> Chain;
        const int32 PelvisBone = Bone(TEXT("pelvis"));
        for (int32 I = Bone(TEXT("head")); I != INDEX_NONE && I != PelvisBone && Chain.Num() < 12; I = Ref.GetParentIndex(I)) Chain.Add(I);
        for (int32 I = Chain.Num() - 1; I >= 0; --I) Link(*FString::Printf(TEXT("to_%s"), *Ref.GetBoneName(Chain[I]).ToString()), Ref.GetParentIndex(Chain[I]), Chain[I]);
        for (const TCHAR* Clav : {TEXT("clavicle_l"), TEXT("clavicle_r")})
            if (Bone(Clav) != INDEX_NONE) Link(*FString::Printf(TEXT("to_%s"), Clav), Ref.GetParentIndex(Bone(Clav)), Bone(Clav));
        Link(TEXT("pelvis_to_head"), PelvisBone, Bone(TEXT("head")));
    }
    for (int32 Leg = 0; Leg < 2; ++Leg)
    {
        const int32 A = Bone(NbLegNames[Leg][0]), B = Bone(NbLegNames[Leg][1]), C = Bone(NbLegNames[Leg][2]);
        if (A == INDEX_NONE || B == INDEX_NONE || C == INDEX_NONE) continue;
        Line += FString::Printf(TEXT(" reach_%s=%.3f/%.3f"), Leg == 0 ? TEXT("l") : TEXT("r"), FVector::Dist(Now[A].GetLocation(), Now[C].GetLocation()),
            FVector::Dist(Was[A].GetLocation(), Was[B].GetLocation()) + FVector::Dist(Was[B].GetLocation(), Was[C].GetLocation()));
    }
    float Ground = 0.f;
    if (Car.ModelRoot)
    {
        const FTransform ModelT = Car.ModelRoot->GetComponentTransform();
        FHitResult Hit;
        const float Low = float(FMath::Min(FL.Z, FR.Z));
        Ground = Car.Surface(ModelT.TransformPosition(FVector(Pel.X, Pel.Y, Low)), Hit) ? float(ModelT.InverseTransformPosition(Hit.ImpactPoint).Z) : 0.f;
    }
    const FVector RelScale = Root.GetScale3D(), WorldScale = Rider->GetComponentTransform().GetScale3D(), BoneScale = Rider->BoneSpaceTransforms[WorstBone].GetScale3D();
    const FVector WorstCS = Now[WorstBone].GetScale3D();
    UE_LOG(LogTemp, Display, TEXT("PALM_BNB4 TICK route=%s t=%.4f pel_up=%.2f ground=%.2f figure_scale=%.4f,%.4f,%.4f world_scale=%.4f,%.4f,%.4f worst_bone_scale=%s:%.4f,%.4f,%.4f worst_cs_scale=%.4f,%.4f,%.4f worst_of_all=%s:%.3f:%.3f air=%d%d heel=%.1f,%.1f ask_l=%.2f,%.2f,%.2f ask_r=%.2f,%.2f,%.2f%s"),
        Route, T, float(Pel.Z) - Ground, Ground, RelScale.X, RelScale.Y, RelScale.Z, WorldScale.X, WorldScale.Y, WorldScale.Z,
        *Ref.GetBoneName(WorstBone).ToString(), BoneScale.X, BoneScale.Y, BoneScale.Z, WorstCS.X, WorstCS.Y, WorstCS.Z,
        WorstLink != INDEX_NONE ? *Ref.GetBoneName(WorstLink).ToString() : TEXT("-"), WorstLink != INDEX_NONE ? Rider->BoneSpaceTransforms[WorstLink].GetTranslation().Size() : 0.,
        WorstLink != INDEX_NONE ? Ref.GetRefBonePose()[WorstLink].GetTranslation().Size() : 0.,
        bNew && GNb.bAir[0] ? 1 : 0, bNew && GNb.bAir[1] ? 1 : 0, bNew ? GNb.HeelDeg[0] : 0.f, bNew ? GNb.HeelDeg[1] : 0.f,
        bNew ? GNb.Ask[0].X : 0., bNew ? GNb.Ask[0].Y : 0., bNew ? GNb.Ask[0].Z : 0., bNew ? GNb.Ask[1].X : 0., bNew ? GNb.Ask[1].Y : 0., bNew ? GNb.Ask[1].Z : 0., *Line);
}
