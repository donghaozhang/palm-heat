#pragma once

#include <cmath>

// The plan of the traffic lights: which way may drive, by the clock alone. Cars, lamps and people on foot all ask here, so they cannot disagree.
// Clock is World->GetTimeSeconds() and Shift is 0 for the whole city. Nothing here knows of actors, so it can be tried out without the engine.
namespace PalmLights
{
enum class ELight : uint8 { None, Green, Amber, Red };

// Drivers who stop for the amber leave the last two seconds of it empty (palm.Traffic.Ahead): one of them goes to the green, or fewer cars would get over than
// when everybody drove on until the red. The reds begin and end as ever.
inline bool bShortAmber = false;

// Seconds. Green is for the traffic along Y of the map, the long roads by the sea; Second is the green along X. Once round is 25 s.
struct FPlan { double Green = bShortAmber ? 9. : 8., Amber = bShortAmber ? 2. : 3., Clear = 2., Second = bShortAmber ? 8. : 7.; };

// Heading: the way he drives, along X or along Y of the map. Shift: seconds by which this crossing is behind the others.
inline ELight LightAt(const FPlan& P, double Clock, double Shift, const FVector2D& Heading)
{
    const bool bAlongY = FMath::Abs(Heading.Y) > FMath::Abs(Heading.X);
    const double First = P.Green + P.Amber + P.Clear, Round = First + P.Second + P.Amber + P.Clear;
    double T = std::fmod(Clock + Shift, Round);
    if (!bAlongY) T = T < First ? T + P.Second + P.Amber + P.Clear : T - First;       // its green begins when the other's red has begun
    const double Mine = bAlongY ? P.Green : P.Second;
    return T < Mine ? ELight::Green : T < Mine + P.Amber ? ELight::Amber : ELight::Red;
}

// May somebody on foot set out over the road that runs along AlongRoad: its cars have red, and will have it for Needs seconds more.
inline bool MayWalk(const FPlan& P, double Clock, double Shift, const FVector2D& AlongRoad, double Needs = 5.)
{
    return LightAt(P, Clock, Shift, AlongRoad) == ELight::Red && LightAt(P, Clock + Needs, Shift, AlongRoad) == ELight::Red;
}
}
