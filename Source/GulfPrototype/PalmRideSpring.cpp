#include "PalmRideSpring.h"

namespace PalmRideSpring
{
constexpr float G = 980.f;

/** One swing: a weight on a spring whose other end moves as well. */
void Swing(float Dt, float Hz, float Damping, float To, float ToRate, float Push, float& Now, float& Rate)
{
    const float W = 2.f * UE_PI * Hz;
    Rate += (W * W * (To - Now) + 2.f * Damping * W * (ToRate - Rate) + Push) * Dt;
    Now += Rate * Dt;
}
}

FPalmRideTune FPalmRideTune::Of(EBuild Build, float MassKg, float Height, float TyreRadius, float FrontX, float RearX, float TrackHalf)
{
    FPalmRideTune T;
    T.Middle = .5f * (FrontX + RearX);
    T.HalfBase = FMath::Max(60.f, .5f * (FrontX - RearX));
    T.HalfTrack = FMath::Max(40.f, TrackHalf);

    // The higher the weight sits over a narrow track or a short base, the further it leans and nods. A heavy car swings slower.
    const float Weight = Height * .36f, Pace = FMath::Pow(1450.f / FMath::Max(400.f, MassKg), .22f);
    // All of it is about a third more than one would measure: from behind the car, at the size it has on the screen, the true few degrees are not seen.
    T.Lean = 7.8f * Weight / T.HalfTrack;
    T.Dive = 9.f * Weight / T.HalfBase;
    T.BounceHz = 1.4f * Pace; T.NodHz = 1.45f * Pace; T.LeanHz = 1.6f * Pace;
    T.Travel = FMath::Clamp(TyreRadius * .36f, 9.f, 16.f);
    if (Build == EBuild::Sports)
    {
        T.BounceHz *= 1.4f; T.NodHz *= 1.4f; T.LeanHz *= 1.4f;
        T.Damping = .35f; T.Dive *= .8f; T.Lean *= .7f; T.Travel *= .85f;
    }
    else if (Build == EBuild::Police)
    {
        T.BounceHz *= 1.15f; T.NodHz *= 1.15f; T.LeanHz *= 1.15f;
        T.Damping = .31f; T.Dive *= .92f; T.Lean *= .86f;
    }
    else if (Build == EBuild::Plain && MassKg > 2000.f)         // pickups and the like: made to carry, and soft without a load
    {
        T.Damping = .23f; T.Dive *= 1.12f; T.Lean *= 1.12f;
    }
    else if (Build == EBuild::Heavy) T.Dive *= .8f;             // its bumper hangs far ahead of the axle
    T.Lean = FMath::Clamp(T.Lean, 2.f, 7.8f);
    T.Dive = FMath::Clamp(T.Dive, 1.4f, 4.4f);
    T.Squat = 1.45f * T.Dive;
    // In a stop the front springs have taken up all that force, and it is gone from one moment to the next: the nose comes up past level and rocks once or twice.
    T.Rebound = Build == EBuild::Heavy ? .22f : Build == EBuild::Sports ? .17f : .19f;
    return T;
}

FPalmRideTune FPalmRideTune::Hefty(EBuild Build, float MassKg, float Height, float TyreRadius, float FrontX, float RearX, float TrackHalf)
{
    FPalmRideTune T = Of(Build, MassKg, Height, TyreRadius, FrontX, RearX, TrackHalf);
    // Two swings a second look like a shiver, one looks like a ton. So the pace says what kind of car it is, and the angle how high it stands.
    const float Weight = Height * .36f;
    const bool bHauls = Build == EBuild::Plain && MassKg > 2000.f, bSmall = Build == EBuild::Plain && TyreRadius < 31.f;
    const float Hz = Build == EBuild::Sports ? 1.72f : Build == EBuild::Police ? 1.36f : Build == EBuild::Heavy ? .72f : bHauls ? 1.02f : 1.24f * FMath::Pow(1350.f / FMath::Max(700.f, MassKg), .3f);
    T.BounceHz = Hz * 1.04f; T.NodHz = Hz; T.LeanHz = Hz * (Build == EBuild::Sports ? 1.2f : 1.04f);
    T.Damping = Build == EBuild::Sports ? .36f : Build == EBuild::Police ? .3f : Build == EBuild::Heavy ? .2f : .25f;
    T.Rebound = Build == EBuild::Sports ? .2f : .15f;
    T.Settles = Build == EBuild::Sports ? .75f : Build == EBuild::Heavy ? .4f : .55f;
    T.Dive = FMath::Clamp((Build == EBuild::Sports ? 9.3f : Build == EBuild::Heavy ? 8.6f : bSmall || Build == EBuild::Police ? 10.f : 10.2f) * Weight / T.HalfBase, 2.6f, 4.4f);
    T.Squat = T.Dive * (Build == EBuild::Sports ? 1.56f : Build == EBuild::Heavy ? 1.55f : 1.58f);           // few cars pull half as hard as they brake
    T.Lean = FMath::Clamp((Build == EBuild::Sports ? 4.8f : Build == EBuild::Heavy ? 8.1f : bHauls || bSmall ? 7.5f : Build == EBuild::Police ? 7.6f : 8.7f) * Weight / T.HalfTrack, 2.6f, 7.2f);
    // There is that much room in the arches: a pickup has more of it than it needs, over the small tyres of a hatchback it is eight centimetres. So that one rises on its light side instead of sinking on the other.
    T.Props = bSmall ? .46f : Build == EBuild::Heavy ? .32f : bHauls ? .2f : .25f;
    T.Travel = bSmall ? 6.4f : FMath::Clamp(TyreRadius * .36f, 9.f, 16.f) * (bHauls ? 1.2f : 1.f);
    T.Kick = Build == EBuild::Sports ? 100.f : Build == EBuild::Heavy ? 80.f : bHauls ? 185.f : 140.f;
    T.Droop = Build == EBuild::Sports ? 12.5f : Build == EBuild::Heavy ? 19.5f : bHauls ? 20.f : bSmall ? 16.f : 14.f;          // as far as the tail comes up in the hardest stop
    return T;
}

float FPalmRideBody::CornerZ(const FPalmRideTune& Tune, int32 Corner) const
{
    const float X = Corner < 2 ? Tune.HalfBase : -Tune.HalfBase, Y = Corner % 2 ? Tune.HalfTrack : -Tune.HalfTrack;
    return Z + X * FMath::Tan(FMath::DegreesToRadians(Nod)) - Y * FMath::Tan(FMath::DegreesToRadians(Lean));
}

void FPalmRideBody::Plane(const FPalmRideTune& Tune, const FPalmRideGround& Ground, float& OutZ, float& OutNod, float& OutLean) const
{
    float H[4];
    for (int32 I = 0; I < 4; ++I) H[I] = Ground.bUnder[I] ? Ground.Height[I] : CornerZ(Tune, I) - 5.f;      // a wheel over nothing holds nothing up
    const float Front = .5f * (H[0] + H[1]), Rear = .5f * (H[2] + H[3]), Left = .5f * (H[0] + H[2]), Right = .5f * (H[1] + H[3]);
    OutZ = .5f * (Front + Rear);
    OutNod = FMath::RadiansToDegrees(FMath::Atan(.5f * (Front - Rear) / Tune.HalfBase));
    OutLean = FMath::RadiansToDegrees(FMath::Atan(.5f * (Left - Right) / Tune.HalfTrack));
}

void FPalmRideBody::Rest(const FPalmRideTune& Tune, const FPalmRideGround& Ground)
{
    Plane(Tune, Ground, GroundZ, GroundNod, GroundLean);
    Z = AimZ = GroundZ; Nod = AimNod = GroundNod; Lean = AimLean = GroundLean;
    Rise = NodRate = LeanRate = 0.f;
}

void FPalmRideBody::Step(float Dt, const FPalmRideTune& Tune, const FPalmRideGround& Ground, float Along, float Across, float Hush)
{
    using PalmRideSpring::G;
    using PalmRideSpring::Swing;
    if (Dt <= 0.f) return;
    if (!Ground.bUnder[0] && !Ground.bUnder[1] && !Ground.bUnder[2] && !Ground.bUnder[3])
    {
        Rise -= G * Dt; Z += Rise * Dt;                         // in the air it falls, and turns on as it left the ground
        Nod += NodRate * Dt; Lean += LeanRate * Dt;
        GroundZ = AimZ = Z; GroundNod = AimNod = Nod; GroundLean = AimLean = Lean;
        return;
    }

    float ToZ, ToNod, ToLean;
    Plane(Tune, Ground, ToZ, ToNod, ToLean);
    const float RiseTo = FMath::Clamp((ToZ - GroundZ) / Dt, -400.f, 400.f), NodTo = FMath::Clamp((ToNod - GroundNod) / Dt, -160.f, 160.f),
        LeanTo = FMath::Clamp((ToLean - GroundLean) / Dt, -200.f, 200.f);
    GroundZ = AimZ = ToZ; GroundNod = ToNod; GroundLean = ToLean;

    const float Damping = FMath::Lerp(Tune.Damping, 1.f, FMath::Clamp(Hush, 0.f, 1.f));
    const float PushAlong = FMath::Clamp(Along / G, -2.2f, 2.2f), PushAcross = FMath::Clamp(Across / G, -2.2f, 2.2f);
    AimNod = ToNod + PushAlong * (PushAlong > 0.f ? Tune.Squat : Tune.Dive);
    AimLean = ToLean - PushAcross * Tune.Lean;

    // A blow is over within a step, too short for a spring to answer: what is more than the tyres could ever do throws the body round at once.
    NodRate += FMath::Clamp((Along - PushAlong * G) * Dt * .018f * Tune.Dive, -75.f, 75.f);
    LeanRate -= FMath::Clamp((Across - PushAcross * G) * Dt * .016f * Tune.Lean, -90.f, 90.f);

    // A corner that has used up its spring is held by the rubber, and one that has stretched it is held by the damper: either turns the body about the others.
    float StopRise = 0.f, StopNod = 0.f, StopLean = 0.f;
    const float NodSlope = FMath::DegreesToRadians(NodRate), LeanSlope = FMath::DegreesToRadians(LeanRate);
    for (int32 I = 0; I < 4; ++I)
    {
        if (!Ground.bUnder[I]) continue;
        const float Press = Ground.Height[I] - CornerZ(Tune, I), Room = Tune.Travel * .75f;
        const float Over = Press > Room ? Press - Room : Press < -Room ? Press + Room : 0.f;
        if (Over == 0.f) continue;
        const float X = I < 2 ? Tune.HalfBase : -Tune.HalfBase, Y = I % 2 ? Tune.HalfTrack : -Tune.HalfTrack;
        const float Goes = Rise + X * NodSlope - Y * LeanSlope;
        const float Push = 340.f * Over - 22.f * Goes, Hold = .25f * (Over > 0.f ? FMath::Max(0.f, Push) : FMath::Min(0.f, Push));     // it never pulls
        StopRise += Hold;
        StopNod += FMath::RadiansToDegrees(Hold * X / FMath::Square(Tune.HalfBase));
        StopLean -= FMath::RadiansToDegrees(Hold * Y / FMath::Square(Tune.HalfTrack));
    }

    Swing(Dt, Tune.BounceHz, Damping, ToZ, RiseTo, StopRise, Z, Rise);
    Swing(Dt, Tune.NodHz, bStands ? FMath::Lerp(FMath::Min(Tune.Damping, Tune.Rebound), 1.f, FMath::Clamp(Hush, 0.f, 1.f)) : Damping, AimNod, NodTo, StopNod, Nod, NodRate);
    Swing(Dt, Tune.LeanHz, Damping, AimLean, LeanTo, StopLean, Lean, LeanRate);

    // And never through the wheels, however hard it comes down.
    float Deepest = 0.f;
    for (int32 I = 0; I < 4; ++I)
        if (Ground.bUnder[I]) Deepest = FMath::Max(Deepest, Ground.Height[I] - CornerZ(Tune, I) - Tune.Travel * 1.25f);
    if (Deepest > 0.f) { Z += Deepest; Rise = FMath::Max(Rise, RiseTo); }
}

void FPalmRideBody::Throw(const FPalmRideTune& Tune, int32 Corner, float Up)
{
    const float X = Corner < 2 ? Tune.HalfBase : -Tune.HalfBase, Y = Corner % 2 ? Tune.HalfTrack : -Tune.HalfTrack, Hold = .25f * Up;
    Rise += Hold;
    NodRate += FMath::RadiansToDegrees(Hold * X / FMath::Square(Tune.HalfBase));
    // With two wheels along a kerb the second one finds the body going over already. It keeps it going and adds nothing, or a pickup would look as if it fell on its side.
    const float Leans = -.75f * FMath::RadiansToDegrees(Hold * Y / FMath::Square(Tune.HalfTrack)), Most = FMath::Abs(Leans);
    LeanRate = Leans > 0.f ? FMath::Max(LeanRate, FMath::Min(LeanRate + Leans, Most)) : FMath::Min(LeanRate, FMath::Max(LeanRate + Leans, -Most));
}

void FPalmRideBody::Sway(float Dt, const FPalmRideTune& Tune, const FPalmRideGround& Ground, float Along, float Across, float Hush)
{
    using PalmRideSpring::G;
    using PalmRideSpring::Swing;
    if (Dt <= 0.f) return;
    if (!Ground.bUnder[0] && !Ground.bUnder[1] && !Ground.bUnder[2] && !Ground.bUnder[3]) { Step(Dt, Tune, Ground, Along, Across, Hush); return; }

    float ToZ, ToNod, ToLean;
    Plane(Tune, Ground, ToZ, ToNod, ToLean);
    // A damper does not pass on all of a kerb: beyond a certain speed it opens. That is why the wheels jump and the body only starts to move.
    const float RiseTo = FMath::Clamp((ToZ - GroundZ) / Dt, -90.f, 90.f), NodTo = FMath::Clamp((ToNod - GroundNod) / Dt, -30.f, 30.f), LeanTo = FMath::Clamp((ToLean - GroundLean) / Dt, -40.f, 40.f);
    GroundZ = ToZ; GroundNod = ToNod; GroundLean = ToLean;

    const float PushAlong = FMath::Clamp(Along / G, -2.2f, 2.2f), PushAcross = FMath::Clamp(Across / G, -2.2f, 2.2f);
    // Springs are soft around the middle and grow stiff towards the end. So one sees an easy stop and a slow corner as well, and the hardest ones still do not lay it on its side.
    const auto Gives = [](float Push) { return Push * (1.f + .4f * FMath::Max(0.f, 1.f - FMath::Abs(Push))); };
    const float Nods = Gives(PushAlong) * (PushAlong > 0.f ? Tune.Squat : Tune.Dive), Leans = -Gives(PushAcross) * Tune.Lean;
    AimNod = ToNod + Nods;
    AimLean = ToLean + Leans;
    // The spring that carries it all is nearly flat, the one that carries nothing stretches: so there is daylight over the wheels on the light side.
    AimZ = ToZ + Tune.Props * (Tune.HalfBase * FMath::Tan(FMath::DegreesToRadians(FMath::Min(FMath::Abs(Nods), 9.f))) + Tune.HalfTrack * FMath::Tan(FMath::DegreesToRadians(FMath::Min(FMath::Abs(Leans), 9.f))));

    // A blow, as in Step. What swings slowly goes on for long, so it gets less of it: a bus that runs into something does not kick up its tail.
    const float Takes = FMath::Min(1.f, Tune.NodHz / 1.35f);
    NodRate += Takes * FMath::Clamp((Along - PushAlong * G) * Dt * .018f * Tune.Dive, -75.f, 75.f);
    LeanRate -= Takes * FMath::Clamp((Across - PushAcross * G) * Dt * .016f * Tune.Lean, -90.f, 90.f);

    // The rubber at the end of the spring. It pushes and never pulls; a corner that has nothing under it any more just hangs.
    float StopRise = 0.f, StopNod = 0.f, StopLean = 0.f;
    const float NodSlope = FMath::DegreesToRadians(NodRate), LeanSlope = FMath::DegreesToRadians(LeanRate);
    for (int32 I = 0; I < 4; ++I)
    {
        const float Over = Ground.bUnder[I] ? Ground.Height[I] - CornerZ(Tune, I) - Tune.Travel * .8f : 0.f;
        if (Over <= 0.f) continue;
        const float X = I < 2 ? Tune.HalfBase : -Tune.HalfBase, Y = I % 2 ? Tune.HalfTrack : -Tune.HalfTrack;
        const float Goes = Rise + X * NodSlope - Y * LeanSlope;
        const float Hold = .25f * FMath::Max(0.f, 300.f * Over - 20.f * Goes);
        StopRise += Hold;
        StopNod += FMath::RadiansToDegrees(Hold * X / FMath::Square(Tune.HalfBase));
        StopLean -= FMath::RadiansToDegrees(Hold * Y / FMath::Square(Tune.HalfTrack));
    }

    // A big swing goes on, the last bit of it is held by what rubs in the springs: once up, once down, and it stands. Without that it would either stop dead or rock like a boat.
    const float Hushed = FMath::Clamp(Hush, 0.f, 1.f), Pace = 1.f + .45f * Hushed;          // who wants to get out does not wait longer than on firm springs
    const auto Held = [Hushed, &Tune](float Damping, float Off, float Rate, float Hz, float Big)
    {
        const float Far = FMath::Sqrt(FMath::Square(Off) + FMath::Square(Rate / (2.f * UE_PI * Hz))) / Big;
        return FMath::Lerp(FMath::Lerp(Tune.Settles, Damping, FMath::SmoothStep(0.f, 1.f, Far)), 1.f, Hushed);
    };
    Swing(Dt, Tune.BounceHz * Pace, Held(Tune.Damping, Z - AimZ, Rise, Tune.BounceHz, 4.f), AimZ, RiseTo, StopRise, Z, Rise);
    // On the brake it goes down once and stays down, and only when the car stands it comes up and rocks.
    const float Brakes = .22f * FMath::Clamp(-PushAlong / .6f, 0.f, 1.f);
    Swing(Dt, Tune.NodHz * Pace, Held(bStands ? Tune.Rebound : Tune.Damping + Brakes, Nod - AimNod, NodRate, Tune.NodHz, 2.2f), AimNod, NodTo, StopNod, Nod, NodRate);
    Swing(Dt, Tune.LeanHz * Pace, Held(Tune.Damping, Lean - AimLean, LeanRate, Tune.LeanHz, 2.6f), AimLean, LeanTo, StopLean, Lean, LeanRate);

    // And never through the wheels, however hard it comes down.
    float Deepest = 0.f;
    for (int32 I = 0; I < 4; ++I)
        if (Ground.bUnder[I]) Deepest = FMath::Max(Deepest, Ground.Height[I] - CornerZ(Tune, I) - Tune.Travel * 1.1f);
    if (Deepest > 0.f) { Z += Deepest; Rise = FMath::Max(Rise, RiseTo); }
}

bool FPalmRideBody::IsStill() const
{
    return FMath::Abs(Z - AimZ) < .12f && FMath::Abs(Nod - AimNod) < .05f && FMath::Abs(Lean - AimLean) < .05f &&
        FMath::Abs(Rise) < .8f && FMath::Abs(NodRate) < .3f && FMath::Abs(LeanRate) < .3f;
}

void FPalmRideWheel::See(const FVector2D& Place, float Z)
{
    for (int32 I = 0; I < Num; ++I)         // the same place twice would soon push the edge out of its memory, and the slower it rolls the sooner
        if (FMath::Abs(Z - Height[I]) < 1.f && FVector2D::DistSquared(Place, At[I]) < 20.) return;
    Last = Num < Most ? Num++ : (Last + 1) % Most;
    At[Last] = Place; Height[Last] = Z;
}

float FPalmRideWheel::Rest(const FVector2D& Hub, const FVector2D& Forward, float Radius, float Under, float Steep)
{
    Lift = Under; Leans = 0.f;
    for (int32 I = 0; I < Num; ++I)
    {
        const float Step = Height[I] - Under;
        if (Step <= 0.f || Step > Climbs) continue;             // no tyre climbs higher than that
        const FVector2D To = At[I] - Hub;
        const float Off = float(To | Forward), Beside = float(To ^ Forward);
        if (FMath::Abs(Off) >= Radius || FMath::Abs(Beside) > .3f * Radius) continue;           // a tyre is about that broad: shoved off a kerb sideways it comes down
        const float Up = Height[I] + FMath::Sqrt(Radius * Radius - Off * Off) - Radius;
        if (Up > Lift) { Lift = Up; Leans = Off; }
    }

    // Some kerbs are a step and some, as the ray sees them, a steep little ramp half a metre long. The drive up to a house is a slope: the level goes along with it, and nothing knocks.
    if (!bKnown) { Level = Under; Was = Hub; Slope = 0.f; bKnown = true; }
    const bool bFace = Steep > .31f;
    const float Goes = (bFace ? 0.f : bMet ? .3f : FMath::Min(.3f, .05f + 1.3f * FMath::Max(Steep, Slope))) * float(FMath::Sqrt(FVector2D::DistSquared(Hub, Was)));
    Level += FMath::Clamp(Under - Level, -Goes, Goes);
    Was = Hub; Slope = bFace ? 0.f : Steep;
    const float Rises = FMath::Max(Lift - Under, FMath::Abs(Under - Level));
    if (Rises < 2.f) bMet = false;
    if (bMet || Rises < 5.f) return 0.f;
    bMet = true;
    return Rises;
}

float FPalmRideWheel::Hop(float Dt, float Road, float Top)
{
    if (!bHops || Dt <= 0.f) { Rides = Floor = Road; Rush = 0.f; bHops = true; return Rides; }
    // The spring presses it down with some three times its weight. The kerb hands it a good part of the speed the tread is lifted with.
    constexpr float Falls = 2600.f, Bounces = .42f;
    const float Lifts = FMath::Clamp((Road - Floor) / Dt, 0.f, 620.f);
    Floor = Road;
    Rush -= Falls * Dt; Rides += Rush * Dt;
    const float Room = FMath::Max(Road, Top);
    if (Rides > Room) { Rides = Room; Rush = FMath::Min(Rush, 0.f); }
    if (Rides <= Road) { Rides = Road; Rush = FMath::Max(Bounces * Lifts, Rush < -120.f ? -.25f * Rush : 0.f); }
    return Rides;
}
