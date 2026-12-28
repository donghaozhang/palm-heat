#pragma once

#include "CoreMinimal.h"

// Where the lens behind a car would like to be, as arithmetic alone: how the car moves goes in, the boom comes out. It asks the world
// nothing, so the same lines run without a game. PalmVehicleCamera.cpp feeds it (palm.DriveCam.Ride) and keeps the lens out of the walls.
//
// Metres, seconds, degrees. No spring is stepped, each is solved: 30 and 120 frames a second draw the same picture.
namespace PalmDriveRig
{
struct FSpring
{
    float X = 0.f, V = 0.f;

    void Set(float To) { X = To; V = 0.f; }
    /** Rate: 1/s. Damping 1 arrives without passing by; below that it swings a little. */
    float To(float Goal, float Rate, float Dt, float Damping = 1.f)
    {
        if (Dt <= 0.f) return X;
        const float D = X - Goal;
        if (Damping >= 1.f)
        {
            const float E = FMath::Exp(-Rate * Dt), K = V + Rate * D;
            X = Goal + (D + K * Dt) * E;
            V = (V - K * Rate * Dt) * E;
        }
        else
        {
            const float Fall = Damping * Rate, Ring = Rate * FMath::Sqrt(1.f - Damping * Damping), E = FMath::Exp(-Fall * Dt);
            const float S = FMath::Sin(Ring * Dt), C = FMath::Cos(Ring * Dt), Was = V;
            X = Goal + E * (D * C + (Was + Fall * D) / Ring * S);
            V = E * (Was * C - (Fall * Was + Rate * Rate * D) / Ring * S);
        }
        return X;
    }
    /** Nothing draws it any more: it runs out. Rate: 1/s. */
    float Coast(float Rate, float Dt)
    {
        const float E = FMath::Exp(-Rate * Dt);
        X += V * (1.f - E) / Rate;
        V *= E;
        return X;
    }
};

inline float Soft(float X, float Most) { return Most > 0.f ? Most * FMath::Tanh(X / Most) : 0.f; }
inline float Between(float From, float To, float X) { return FMath::Clamp((X - From) / (To - From), 0.f, 1.f); }
inline float Smooth(float From, float To, float X) { const float T = Between(From, To, X); return T * T * (3.f - 2.f * T); }
/** Starts and ends without a jerk. */
inline float Smoother(float T) { T = FMath::Clamp(T, 0.f, 1.f); return T * T * T * (T * (6.f * T - 15.f) + 10.f); }
/** Nor does this, but it goes on evenly in between: its fastest is 1.43 of the mean, and not 1.88. For a long way round, where what flies past would blur. */
inline float Glide(float T)
{
    constexpr float In = .25f, Out = .35f, Pace = 1.f / (1.f - .5f * (In + Out));
    const auto Ramp = [](float X) { return X * X * X * (1.f - .5f * X); };
    T = FMath::Clamp(T, 0.f, 1.f);
    return T < In ? Pace * In * Ramp(T / In) : T > 1.f - Out ? 1.f - Pace * Out * Ramp((1.f - T) / Out) : Pace * (T - .5f * In);
}

/** What one kind of car wants. Rest: standing. Fast: as fast as this very car gets on a level road. */
struct FShape
{
    float DistRest = 5.9f, DistFast = 5.f;              // from the middle of the car to the lens
    float HighRest = 2.25f, HighFast = 1.7f;            // of the lens over the road
    float FovRest = 54.f, FovFast = 77.f;               // up and down
    float HorizonRest = .385f, HorizonFast = .445f;     // where the horizon lies in the picture; 0 is the upper edge
    float TurnRest = .36f, TurnFast = .18f;             // seconds the boom hangs behind the car's nose in a bend
    float Follow = .62f;                                // how much of a slide it follows instead of the nose
    float LeadTime = .5f, LeadMost = 14.f;              // seconds of the bend the lens looks ahead; how far it may turn from the car
    float Give = 3.2f, GiveMost = .85f;                 // lengthways: how stiff the boom is (1/s), and how far it gives
    float Lean = .24f, LeanMost = 3.f;                  // degrees for each m/s2 sideways
    float BackRoom = 1.2f, BackHigh = .7f, BackWide = 6.f;  // what it adds while the car reverses: the ground behind its tail comes into the picture
    // palm.ChaseCam: the lens has a weight of its own. 0: all of it as it was without.
    float Weight = 0.f;
    float Runs = .3f, RunsBack = 2.1f, RunsUp = 1.5f;    // metres for each m/s2 lengthways; how far it falls behind at most, how far it runs up
    float Swings = .74f;                                // 1 comes round behind the car without passing by, below that it swings a little
};

/** What the car does in this frame. */
struct FCar
{
    float Heading = 0.f;        // where its nose points
    float Slip = 0.f;           // from there to where it really goes
    float Forward = 0.f, Speed = 0.f, Top = 25.f;
    float YawRate = 0.f;        // degrees a second
    float SteerRate = 0.f;      // the same, as its front wheels ask for it: known before the car turns
    float LongAccel = 0.f, SideAccel = 0.f;
    float Power = 0.f;          // the pedal, 0 to 1
};

/** The four gears the engine is heard to have (UPalmCarSound), for the nod at a change. */
struct FGears
{
    int32 Gear = 0;
    float Since = 1.f;
    /** 1 in the frame it changes up, -1 down. Speed: in parts of the engine's top speed. */
    int32 Turn(float Speed, float Push, float Dt)
    {
        static constexpr float Reach[] = { .30f, .52f, .78f, 1.15f };
        Since += Dt;
        if (Since <= .45f) return 0;
        const int32 Was = Gear;
        if (Gear < 3 && Speed > Reach[Gear] * FMath::Lerp(.56f, .88f, Push)) ++Gear;
        else if (Gear > 0 && Speed < Reach[Gear - 1] * FMath::Lerp(.40f, .62f, Push)) --Gear;
        if (Gear != Was) Since = 0.f;
        return Gear - Was;
    }
};

/** A blow. The car stops dead and the lens, which has a weight, runs on towards it, stands there for a moment and goes back without haste. */
struct FBlow
{
    static constexpr float In = .17f, Holds = .46f, Out = 1.25f, Jolt = .15f;
    float Since = 100.f, Hard = 0.f, From = 0.f, Side = 0.f;

    // palm.ChaseCam.Blow: as long as it is hard. A knock is over in half a second, a wall at sixty in one and a half.
    bool bGraded = false;
    float InFor = In, HoldsFor = Holds, OutFor = Out, Tired = 0.f;

    /** InHard: 0 to 1. InSide: 1 where the blow comes from the right. */
    void Hit(float InHard, float InSide)
    {
        if (bGraded)
        {
            // One blow is one move. While the lens is still up there only a clearly harder one counts, and soon after another it is worth less:
            // a car that rattles along a wall does not sway the picture for seconds, and a scratch does not throw the lens back out.
            const float Is = Near();
            InHard *= 1.f - .5f * Tired;
            if (InHard < .03f || InHard <= Is + .08f) return;
            From = Is; Hard = InHard; Side = InSide; Since = 0.f; Tired = 1.f;
            InFor = .2f + .08f * Hard; HoldsFor = .05f + .22f * Hard; OutFor = .4f + .6f * Hard;
            return;
        }
        if (InHard < .02f || (Since < .5f && InHard <= Hard)) return;
        From = Near();          // from where the last one has left it
        Hard = InHard; Side = InSide; Since = 0.f;
        InFor = In; HoldsFor = Holds; OutFor = Out;
    }
    void Move(float Dt) { Since += Dt; Tired *= FMath::Exp(-Dt / 1.6f); }
    /** 0 where it would like to be, 1 all the way up. */
    float Near() const
    {
        if (Since < InFor) return FMath::Lerp(From, Hard, Smooth(0.f, 1.f, Since / InFor));         // five frames of a film, and none of them a leap
        return Hard * (1.f - Smoother((Since - InFor - HoldsFor) / OutFor));
    }
    /** One nod, down and up again, and it is over. */
    float Nods() const { return Since < Jolt ? Hard * FMath::Sin(Since / Jolt * 3.14159f) : 0.f; }
};

/** Round what stands behind the car. Feelers to both sides say which share of the boom there is room for, now and in a moment, a few of them a frame and next to none while nothing is near.
 *  The boom swings to where that costs the least, early and on a spring, and comes back without haste once it has been free behind the car for a while. */
struct FDodge
{
    static constexpr int32 Ways = 9;
    static constexpr float Way[Ways] = { 0.f, -9.f, 9.f, -18.f, 18.f, -28.f, 28.f, -40.f, 40.f };        // degrees
    float Open[Ways] = {};
    FSpring Slide;
    float Goal = 0.f, Free = 0.f;
    int32 Next = 0, Known = 0, Beat = 0;        // known: how many sides have been felt since something came near

    void Clear() { *this = FDodge(); }
    /** It is on its way to a side where there is room: nothing else has to be done about it. */
    bool Leads() const
    {
        for (int32 I = 1; I < Ways; ++I) if (Way[I] == Goal) return Known > 0 && Open[I] > .93f;
        return false;
    }
    /** Nobody asks for it now. */
    void Rest(float Dt)
    {
        Goal = Free = 0.f;
        Known = 0;
        if (FMath::Abs(Slide.X) > .01f) Slide.To(0.f, 3.f, Dt); else Slide.Set(0.f);
    }
    /** Feel(degrees): 0 to 1. Dear: how dear an angle is, 1 as usual, more where his hand holds the picture. */
    template <class FFeel>
    void Move(FFeel&& Feel, float Dt, int32 Most, float Dear = 1.f)
    {
        if (Known > 0 || (++Beat & 1) || Dt > .025f) Open[0] = Feel(0.f);
        Free = Open[0] > .97f ? Free + Dt : 0.f;
        if (Open[0] > .97f && Goal == 0.f && FMath::Abs(Slide.X) < .5f) { Known = 0; Slide.To(0.f, 2.f, Dt); return; }
        for (int32 I = Known < Ways - 1 ? Most * 2 : Most; I > 0; --I)
        {
            Next = Next % (Ways - 1) + 1;
            Open[Next] = Feel(Way[Next]);
            Known = FMath::Min(Known + 1, Ways - 1);
        }
        if (Known >= Ways - 1)
        {
            const auto Costs = [this, Dear](int32 I) { return 2.4f * (1.f - Open[I]) + Dear * (.011f * FMath::Abs(Way[I]) + .007f * FMath::Abs(Way[I] - Slide.X)); };
            int32 Best = 0, Is = 0;
            for (int32 I = 1; I < Ways; ++I)
            {
                if (Costs(I) < Costs(Best)) Best = I;
                if (Way[I] == Goal) Is = I;
            }
            if (Costs(Best) < Costs(Is) - .07f) Goal = Way[Best];
        }
        if (Free > .6f) Goal = 0.f;
        // Out at once. Back is another matter: what stands in a row is one thing, and not many.
        const bool bOut = Goal * Slide.X < 0.f || FMath::Abs(Goal) > FMath::Abs(Slide.X);
        Slide.To(Goal, bOut ? 4.6f : 2.f, Dt);
    }
};

struct FRig
{
    FSpring Turn, Rush, Along, Back, Bends, Look, Punch, Nod, Lean, Used;
    FBlow Blow;
    float Yaw = 0.f;            // of the boom

    // What comes out.
    float Dist = 5.9f, High = 2.25f, Fov = 54.f, Horizon = .385f;

    void Snap(const FShape& A, const FCar& C)
    {
        *this = FRig();
        Yaw = C.Heading;
        Rush.Set(RushOf(C));
        Put(A);
    }

    static float RushOf(const FCar& C) { return FMath::Clamp(C.Speed / FMath::Max(8.f, C.Top), 0.f, 1.1f); }

    void Move(const FShape& A, const FCar& C, float Dt, float Feel = 1.f)
    {
        Rush.To(RushOf(C), 3.6f, Dt);

        // Round: behind the nose, but where the car slides it goes along with the slide, and in a spin it keeps looking down the road
        // until the spin is nearly over. Rolling backwards is no slide.
        const float Aside = FMath::Abs(C.Slip);
        const float Slides = FMath::Lerp(A.Follow, .92f, Smooth(15.f, 50.f, Aside)) * Between(2.f, 8.f, C.Speed) * (1.f - Smooth(100.f, 145.f, Aside));
        float Late = FMath::Lerp(A.TurnRest, A.TurnFast, Between(0.f, 22.f, C.Speed));
        if (A.Weight > 0.f) Late *= (1.f - .4f * Back.X) / (1.f + FMath::Square(FMath::FindDeltaAngleDegrees(C.Heading, Yaw) / 45.f));      // the farther behind, the harder it pulls: round and round on the spot he still sees where he goes
        const float Most = 95.f * Late;
        // 95 degrees a second at most: a car spun by its handbrake turns faster, and a street that flies by like that makes people sick.
        const float Off = FMath::Clamp(FMath::FindDeltaAngleDegrees(C.Heading + C.Slip * Slides, Yaw), -Most, Most);
        Turn.X = Off;
        Yaw = FMath::UnwindDegrees(Yaw + Turn.To(0.f, 2.f / Late, Dt, A.Weight > 0.f ? A.Swings : 1.f) - Off);

        // The bend: the lens turns into it, so the inside comes into the picture and the car moves over to the outside. Only as far as the bend has
        // gone on: in a swerve from lane to lane it would swing half as far again as the car does. Out of the bend it is let go at once.
        const float Asks = (.55f * C.YawRate + .45f * C.SteerRate) * Between(2.5f, 10.f, C.Forward);
        Bends.To(Asks, 2.6f, Dt);
        const float Bend = Asks * Bends.X > 0.f ? FMath::Sign(Asks) * FMath::Min(FMath::Abs(Asks), FMath::Abs(Bends.X)) : 0.f;
        const float Nose = FMath::Clamp(FMath::FindDeltaAngleDegrees(Yaw, C.Heading), -30.f, 30.f) * Between(1.f, 6.f, C.Speed);
        // With a weight it is the eye that goes first: it turns into the bend with the wheel, while the boom has not begun to come round.
        const float Early = A.Weight > 0.f ? Soft(.2f * C.SteerRate * Between(2.5f, 9.f, C.Forward), 9.f) : 0.f;
        Look.To(Soft(.3f * Nose + Bend * A.LeadTime + Early, A.LeadMost), A.Weight > 0.f ? 6.f : 7.f, Dt);
        Back.To(Between(.7f, 2.4f, -C.Forward), 2.6f, Dt);
        if (A.Weight > 0.f)
        {
            // The pull of the car is felt in full, and nobody can overlook it: it is gone before the lens has begun to run, and under the brakes the lens is nearly at its bumper.
            // As the pull goes on the lens gets used to it and catches up.
            const float Pulls = FMath::Clamp(C.LongAccel, -13.f, 9.f) * (1.f - Back.X), Much = A.Weight * Feel;
            Used.To(FMath::Max(0.f, Pulls), 1.5f, Dt);
            const float Felt = Pulls > 0.f ? Pulls - .55f * FMath::Min(Pulls, Used.X) : Pulls;
            Along.To(Soft(Felt * A.Runs, Pulls > 0.f ? A.RunsBack : A.RunsUp) * Much, A.Give, Dt, .72f);
            Punch.To(FMath::Clamp(C.LongAccel * (Pulls > 0.f ? .85f : .95f), -7.5f, 6.f) * Much, 4.2f, Dt);
            Nod.To(FMath::Clamp(C.LongAccel * .3f, -2.6f, 1.6f) * Much, 6.f, Dt, .7f);
            Lean.To(FMath::Clamp(C.SideAccel * A.Lean, -A.LeanMost, A.LeanMost) * Feel, 4.4f, Dt, .8f);
            Blow.Move(Dt);
            return Put(A);
        }

        // Lengthways it hangs on a spring: the car leaps away from it and it runs up when the brakes bite.
        const float Give = A.Give * A.Give;
        Along.To(Soft(FMath::Clamp(C.LongAccel, -13.f, 9.f) / Give, A.GiveMost) * Feel, A.Give, Dt, .82f);
        Punch.To(FMath::Clamp(C.LongAccel * .3f, -2.4f, 2.f) * Feel, 5.f, Dt);
        Nod.To(FMath::Clamp(C.LongAccel * .11f, -1.3f, .8f) * Feel, 6.f, Dt, .75f);
        Lean.To(FMath::Clamp(C.SideAccel * A.Lean, -A.LeanMost, A.LeanMost) * Feel, 5.f, Dt);
        Put(A);
    }

    /** The engine changed up: for a moment nothing pushes. */
    void Shift(float Feel)
    {
        Along.V -= .6f * Feel; Nod.V -= 3.f * Feel;
    }

private:
    void Put(const FShape& A)
    {
        const float R = FMath::Clamp(Rush.X, 0.f, 1.1f);
        Dist = FMath::Lerp(A.DistRest, A.DistFast, R) + Along.X + A.BackRoom * Back.X;
        High = FMath::Lerp(A.HighRest, A.HighFast, Smooth(.05f, .65f, R)) + A.BackHigh * Back.X;
        Fov = FMath::Lerp(A.FovRest, A.FovFast, R) + Punch.X + A.BackWide * Back.X;
        Horizon = FMath::Lerp(A.HorizonRest, A.HorizonFast, R) - .12f * Back.X;
        if (A.Weight > 0.f)         // left behind it sinks to the road, and under the brakes it looks down on the boot
        {
            High += Along.X > 0.f ? -.16f * Along.X : -.1f * Along.X;
            if (const float Near = Blow.Near(); Near > 0.f) { Fov = FMath::Max(Fov - 4.f * Near, A.FovRest - 7.f); High -= .2f * Near; }
        }
    }
};

/** How far up the lens has to look for the horizon to lie there in the picture. Mostly less than nothing: down. */
inline float PitchFor(float Horizon, float Fov)
{
    return -FMath::RadiansToDegrees(FMath::Atan((1.f - 2.f * Horizon) * FMath::Tan(FMath::DegreesToRadians(Fov) * .5f)));
}

/** What a car reaches on a level road, m/s: where its motor (cm/s2, less the faster it goes) no longer beats rolling and wind. */
inline float TopOf(float TopSpeed, float Motor)
{
    if (TopSpeed < 100.f || Motor < 40.f) return 20.f;
    return .01f * FMath::Sqrt((Motor - 30.f) / (Motor / (TopSpeed * TopSpeed) + .000042f));
}
}
