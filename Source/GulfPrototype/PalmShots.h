#pragma once

#include "CoreMinimal.h"

class AActor;
class UWorld;

// The ways to film somebody: where a camera may stand, how it goes along, and which of them suits the place and the moment. It thinks a few rays a frame and
// moves no camera itself; UPalmDirector does.
namespace PalmShots
{
enum class EKind : uint8 { Kerb, Tele, Low, Nose, Crane, Shoulder, Push, Orbit, Drone, Mount, Wide, Path, Count };
const TCHAR* Name(EKind Kind);
/** Count, if there is none of that name. */
EKind Named(const FString& Word);

struct FShot
{
    EKind Kind = EKind::Kerb;
    // From him, as he is turned; in the world where it stands or goes a way of its own. Round him: how far, at which angle, how high.
    FVector From = FVector::ZeroVector, To = FVector::ZeroVector;
    FVector LookFrom = FVector::ZeroVector, LookTo = FVector::ZeroVector;   // a way of its own; for the others from him, as he is turned, and nothing where they look at him
    float FovFrom = 50.f, FovTo = 50.f;     // where bFits: the narrowest and the widest, and he fills his part of the picture
    float Seconds = 5.f, Blur = 0.f, Hand = 0.f;
    float Ahead = 0.f;                      // looks where he goes, so far before him, and not at him
    float Rest = 0.f;                       // so many seconds it stands at its beginning, before it goes
    bool bWorld = false, bFits = false;
    bool bWatches = false;                  // a way of its own, but it looks at him
};

/** What is known of him in this frame. */
struct FSubject
{
    TWeakObjectPtr<const AActor> Who;
    bool bCar = false;
    FVector At = FVector::ZeroVector, Going = FVector::ZeroVector;     // cm, cm a second
    double Yaw = 0., Turning = 0.;          // degrees, degrees a second
    FVector Half = FVector(35., 35., 92.);
    double Drop = 92.;                      // how far below him the ground is
    bool bChased = false;
    FVector Sun = FVector::ZeroVector;      // towards it; zero: there is none, or he is in the shade

    FVector Heart() const { return At + FVector(0., 0., bCar ? 35. : 42.); }
    /** Where he will be in so many seconds, round the corner if he is turning, and how he will be turned. */
    FVector Soon(double In, double* OutYaw = nullptr) const;
    bool Moves() const { return Going.SizeSquared2D() > FMath::Square(bCar ? 260. : 60.); }
};

/** What the last pictures were, so that the next is another. */
struct FBefore
{
    EKind Last = EKind::Count, Earlier = EKind::Count;
    FVector Way = FVector::ZeroVector;      // from him to the last camera, flat
    double Side = 0.;                       // which side of his way it was on; 0 where it does not matter
    int32 Misses = 0;                       // so many times in a row there was no place at all
};

struct FPlan
{
    TArray<FShot, TInlineAllocator<8>> Tries;
    int32 At = 0, Sample = 0, Blocked = 0;
    float Score = 0.f, Best = -100.f;
    FShot Chosen;
    double Lead = 0., Made = 0.;            // so many seconds until it is wanted; when it was begun
    FString By;                             // what was in the way first, for the log
    bool bBegun = false, bReady = false;
    bool Found() const { return Best > -50.f; }
    /** A cut to it is better than none. */
    bool Worth() const;
};

/** The pictures that suit him now, in no order. Why: what has just changed (turn, stop, go), or nothing. */
void Offer(FPlan& Plan, const FSubject& Him, const FBefore& Before, const TCHAR* Why, double Lead, EKind Only = EKind::Count);
/** Tries them out with at most so many rays. True: it has done. */
bool Think(FPlan& Plan, const FSubject& Him, const FBefore& Before, int32 Rays);

/** Carries one picture from its beginning to its end. */
class FRig
{
public:
    void Begin(const FShot& Shot, const FSubject& Him);
    /** Real seconds. Nothing, or why the picture is over; it can go on for a moment all the same, unless he is gone. */
    const TCHAR* Tick(const FSubject& Him, float Step, FVector& OutAt, FRotator& OutWay, float& OutFov);
    const FShot& Shot() const { return Its; }
    double Age() const { return Clock; }
    double Left() const { return Its.Seconds + Its.Rest - Clock; }
    /** How far away it has to be sharp: he, or what a way of its own looks at. */
    float Sharp() const { return float(Away); }

private:
    FShot Its;
    double Clock = 0., Yaw = 0., High = 0., Unseen = 0., Tight = 0., Reach = 1., Away = 1000.;
    FVector Lead = FVector::ZeroVector;
    FRotator Aim = FRotator::ZeroRotator;
    float Fov = 50.f;
    int32 Frame = 0;
    bool bPassing = false;                  // somebody drives by between them
};
}
