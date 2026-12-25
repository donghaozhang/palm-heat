#pragma once

#include "CoreMinimal.h"
#include "PalmDriveRig.h"

class APalmVehicle;
class UWorld;
namespace PalmShots { struct FBefore; struct FPlan; struct FShot; struct FSubject; }

// The cameras a film crew has for a car: one by its front wheel, a hand above the road; one low behind it; one far beside it with a long lens; one that runs away
// before its nose; and one that waits at the kerb and is swept round as it goes by. Each has a weight. It hangs on springs: the car leaps away from it, it runs on
// when the car brakes, and in a bend it is outside before the car is, and looks at where the road goes. It feels a second ahead for what will stand in its way.
// PalmShots says which of them has room and carries it, PalmCut which comes next. palm.Shots.Rig 0: a car is filmed as it was before there were any.
namespace PalmCarRig
{
enum class EMove : uint8 { None, Low, Tail, Side, Front, Pass, Count };

bool IsOn();
const TCHAR* Name(EMove Move);
/** None, if there is none of that name. */
EMove Named(const FString& Word);
/** It is one of the kinds that belong to these cameras while they are on: a car, or a motorbike. */
bool Has(const PalmShots::FSubject& Him);

/** The pictures of that move there may be of him, from both sides. Hand: the side on which the last cameras were. bNamed: somebody asked for just that. */
void Offer(PalmShots::FPlan& Plan, EMove Move, const PalmShots::FSubject& Him, const PalmShots::FBefore& Before, double Hand, double Lead, bool bNamed);
/** There is room for one that goes along: for its arm from the car, and at the end of it. Base: where he will be, turned like that. */
bool Fits(const PalmShots::FSubject& Him, const PalmShots::FShot& Shot, const FVector& Base, double Yaw, const FVector& Eye, int32& Rays, FString& By);
/** For the one at the kerb: how much of him is behind people, posts and the like that are nearer to that lens, on the average while he comes. 0 nothing, 1 all of him. In: when it begins. */
float Veiled(const PalmShots::FSubject& Him, const PalmShots::FShot& Shot, double In, int32& Rays);

/** Carries one of them. No spring is stepped, each is solved, and what is not solved goes in steps of its own: 30 and 120 frames a second draw the same way. */
class FCrane
{
public:
    /** Nothing, or why the picture is over. Clock: real seconds since it began; it moves in the time of the world. */
    const TCHAR* Tick(const PalmShots::FSubject& Him, const PalmShots::FShot& Shot, double Clock, FVector& OutAt, FRotator& OutWay, float& OutFov);
    double Sharp() const { return Away; }
    /** Something has been between them just now. */
    bool Covered() const { return Out > 2; }
    void Say(const PalmShots::FShot& Shot, double Clock, const TCHAR* Why) const;

private:
    using FSpring = PalmDriveRig::FSpring;
    static constexpr int32 Looks = 4, Points = 5;

    FSpring Turn, Bend, Line;                   // how far its frame is behind the nose of the car; the bend it feels coming, degrees a second
    FSpring Long, Wide, Tall, Floor, Road;      // cm: before the car and to its right, over the ground; how much higher that is under the lens than under the car
    FSpring Short, Lift;                        // so much of its way out it gives up for want of room; cm it goes up to see him
    FSpring Pan, Tilt, Zoom, Lean, Bump, Jolt;
    double Yaw = 0., Away = 500.;
    FVector Eye = FVector::ZeroVector, Saw = FVector::ZeroVector;
    float Near[Looks] = {}, Freed = 0.f, Tight = 0.f, Unseen = 0.f, Shown = 0.f, Bounce = 0.f, Fov = 50.f;
    float Swap = 1.f, SwapIn = 0.f, Nearer = 0.f, DodgeIn = 0.f;
    int32 Next = 0, Point = 0, Out = 0, Frame = 0, Odd = 0;
    uint32 Cover = 0;                           // which points of the car are hidden

    // the one at the kerb
    double PanAt = 0., TiltAt = 0., PanGoes = 0., TiltGoes = 0., WasYaw = 0., WasPitch = 0., Gone = -1.;
    float Folk = 0.f;                           // seconds somebody on foot has been before him
    bool bFolk = false;

    // for the log
    float Behind = 0.f, On = 0.f, Aside = 0.f, Swept = 0.f, Pressed = 0.f, Hidden = 0.f;
    int32 Dodges = 0, Swaps = 0;
    double Cost = 0.;

    const TCHAR* Goes(const PalmShots::FSubject& Him, const APalmVehicle& Car, const UWorld& World, const PalmShots::FShot& Shot, double Part, float Dt, bool bFirst, FRotator& OutWay);
    const TCHAR* Stands(const PalmShots::FSubject& Him, const APalmVehicle& Car, const UWorld& World, const PalmShots::FShot& Shot, float Dt, bool bFirst, FRotator& OutWay);
};
}
