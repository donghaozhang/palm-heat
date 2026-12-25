#pragma once

#include "CoreMinimal.h"
#include "PalmTrafficAhead.h"

// How the drivers of the traffic get on with each other: they see a red light and a queue from afar and roll up to it, they work out at a crossing without lights
// who is there first and who has to wait (palm.Traffic.Foresee), they pass one who dawdles (palm.Traffic.Overtake), and they pull over for a siren
// (palm.Traffic.PullOver). As in PalmTrafficAhead.h, On is centimetres along the lane from the middle of the car and Side centimetres to the left of its line.
// Nothing here knows of actors, so it can be tried out without the engine.
namespace PalmManners
{
using PalmAhead::FSpan;
using PalmAhead::FOther;
// The speed at which he comes to rest so far on with an even foot on the brake, and lets go of it a little at the last.
inline double RollsUp(double Room, double Brake, double Goes = 0.)
{
    if (Room <= 0.) return FMath::Max(0., Goes);
    const double Even = FMath::Sqrt(Goes * Goes + 2. * Brake * Room);
    return Room < 140. && Goes < 60. ? FMath::Min(Even, 45. + Room * 1.35) : Even;
}

// The next crossing on his way, from where he sees the traffic there.
struct FCrossing
{
    int32 J = INDEX_NONE;
    FVector2D In = FVector2D::ZeroVector, Out = FVector2D::ZeroVector;     // how he comes and how he leaves
    float Room = 0.f;           // cm from his nose to the line; negative: he is over it
    bool bMain = false;         // he is on the street with the right of way
    bool bLights = false;
    float Waited = 0.f;         // seconds he has stood there for others
    float Till = 0.f;           // it is his turn: so long he does not ask anew
    float Turn = 0.f;           // he has stood there for so long that it is his turn whoever comes: until then the others stop for him
    float Seen = -1.f;          // when this was worked out
    uint32 For = 0;             // the number of the one he lets go first
    bool bStands = false;       // something stands in the middle of it that will not drive off
    bool bFull = false;         // or of the last one in the street he wants into, which has no room for him
};

inline bool TurnsLeft(const FCrossing& C) { return FVector2D::CrossProduct(C.In, C.Out) < -.7; }
inline bool GoesOn(const FCrossing& C) { return FVector2D::DotProduct(C.In, C.Out) > .7; }

// The greater goes first: the street with the right of way before the other, and of two that come at each other the one who does not turn left.
inline int32 Rank(const FCrossing& C) { return (C.bMain ? 2 : 0) + (TurnsLeft(C) ? 0 : 1); }

// Their ways through the crossing cross or run together. They keep to the right, so two that turn right never meet unless they leave by the same street.
inline bool Meet(const FCrossing& A, const FCrossing& B)
{
    const double Ins = FVector2D::DotProduct(A.In, B.In);
    if (Ins > .7) return false;                                                     // one behind the other
    if (FVector2D::DotProduct(A.Out, B.Out) > .7) return true;                      // into the same street
    if (Ins < -.7) return TurnsLeft(A) != TurnsLeft(B) && (TurnsLeft(A) ? GoesOn(B) : GoesOn(A));      // they come at each other
    const bool bRightA = !TurnsLeft(A) && !GoesOn(A), bRightB = !TurnsLeft(B) && !GoesOn(B);
    if (bRightA || bRightB) return false;                                           // one comes from the side, and one of them only goes round the corner
    // The one on the left of the other crosses his way whatever he does, unless he goes left and the other one leaves by the street he came in by on the near side.
    return true;
}

// Seconds from now until his tail is out of the way of the others: from where he is, over the line and through the middle.
inline double Clears(double Room, double Reach, double Length, double Speed, double Through)
{
    const double Way = FMath::Max(0., Room) + Reach + 520. + Length, Gains = 260.;
    const double V = FMath::Clamp(Speed, 0., Through), Up = (Through - V) / Gains, On = V * Up + .5 * Gains * Up * Up;
    return On > Way ? (FMath::Sqrt(V * V + 2. * Gains * Way) - V) / Gains : Up + (Way - On) / Through;
}

// What he is about while he passes somebody who drives too slowly for him.
enum class EPass : uint8 { None, Signals, Beside, Back };
struct FPass
{
    EPass Step = EPass::None;
    uint32 What = 0;            // the number of that one
    int32 Stop = INDEX_NONE;    // the corner he was on his way to
    float Behind = 0.f;         // seconds he has had to hold back behind it
    float Since = 0.f, Next = 0.f, NextLook = 0.f;
    float Side = 0.f;           // so far to the left of his line he drives by
    float Fast = 0.f;           // and so fast
    bool bOut = false;          // on his way back: there is no room yet, he stays out
};

// Drives past Slow on the left, picks up from Speed to Fast on the way: how long that takes until he can pull in before it, and how much road.
struct FTakes { double Seconds = 0., Road = 0.; };
inline FTakes Takes(const FSpan& Slow, double Goes, double OwnHalf, double Fast, double Speed = 0.)
{
    const double Gains = FMath::Max(120., Fast - Goes), Has = FMath::Max(0., Slow.To + OwnHalf + 420.), Picks = 230.;
    const double Now = FMath::Clamp(Speed - Goes, 0., Gains), Up = (Gains - Now) / Picks, On = Now * Up + .5 * Picks * Up * Up;
    FTakes Out;
    Out.Seconds = .4 + (On > Has ? (FMath::Sqrt(Now * Now + 2. * Picks * Has) - Now) / Picks : Up + (Has - On) / Gains);
    Out.Road = Goes * Out.Seconds + Has;
    return Out;
}

// May he: nobody comes at him on a part of the street he needs, nobody is in it before him or comes up in it from behind, and there is a gap to pull in to.
// More is the road he wants to have over: before he pulls out he asks for more than when he is out there, so he seldom has to think better of it.
inline bool MayPass(const TArray<FOther, TInlineAllocator<32>>& Others, const FOther& Slow, double Side, const FVector2D& Own, double Speed, double Fast, double More)
{
    FTakes T = Takes(Slow.Span, Slow.Goes, Own.X, Fast, Speed);
    T.Road += More;
    for (const FOther& O : Others)
    {
        if (O.Id == Slow.Id) continue;
        const FSpan& S = O.Span;
        if (O.Goes < -60.)
        {
            if (S.To < -Own.X || S.Right > Side + Own.Y + 45.) continue;
            if (S.From + O.Goes * T.Seconds < T.Road + Own.X + 300.) return false;
            continue;
        }
        if (S.Meets(Side, Own.Y + 35.) && !S.Meets(0., Own.Y - 40.))
        {
            if (S.To > -Own.X && S.From + O.Goes * T.Seconds < T.Road + Own.X + 500.) return false;
            if (S.To <= -Own.X && O.Goes > Speed + 40. && S.To > -Own.X - 600. - (O.Goes - Speed) * 2.5) return false;
            continue;
        }
        // Before the slow one in his own lane: room for him, and for its getting no slower.
        if (S.Meets(0., Own.Y + 10.) && S.To > Slow.Span.To && S.From + O.Goes * T.Seconds < T.Road + Own.X + 350.) return false;
    }
    return true;
}
}
