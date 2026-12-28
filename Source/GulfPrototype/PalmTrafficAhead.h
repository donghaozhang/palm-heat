#pragma once

#include "CoreMinimal.h"

// What a driver of the traffic makes of the road farther on than the few metres before his nose: something stands in his lane and will not drive off by itself,
// how far he has to leave his line to pass it, and whether those who come the other way leave him the time for it (palm.Traffic.Ahead). And who of those that
// wait for each other in a ring gives in (palm.Traffic.Jam).
// All of it is in the frame of his lane: On is centimetres along it from the middle of his car, Side is centimetres to the left of its line.
// Nothing here knows of actors, so it can be tried out without the engine.
namespace PalmAhead
{
struct FSpan
{
    double From = 0., To = 0.;          // On: its near end and its far end
    double Right = 0., Left = 0.;       // Side: its edges
    bool Meets(double Middle, double Half) const { return Left > Middle - Half && Right < Middle + Half; }
    void Take(const FSpan& O) { From = FMath::Min(From, O.From); To = FMath::Max(To, O.To); Right = FMath::Min(Right, O.Right); Left = FMath::Max(Left, O.Left); }
};

// A box, half as long and as wide as Half, whose middle is To away from the middle of his car. Beside: how far he is to the left of the line himself.
inline FSpan SpanOf(const FVector2D& To, const FVector2D& Nose, const FVector2D& Half, const FVector2D& Way, double Beside)
{
    const FVector2D ToLeft(Way.Y, -Way.X);
    const double On = FVector2D::DotProduct(To, Way), Side = FVector2D::DotProduct(To, ToLeft) + Beside;
    const double Same = FMath::Abs(FVector2D::DotProduct(Nose, Way)), Askew = FMath::Abs(FVector2D::DotProduct(Nose, ToLeft));
    const double Long = Half.X * Same + Half.Y * Askew, Wide = Half.X * Askew + Half.Y * Same;
    return {On - Long, On + Long, Side - Wide, Side + Wide};
}

struct FOther
{
    FSpan Span;
    double Goes = 0.;           // cm/s along his lane; negative: it comes at him
    uint32 Id = 0;
    bool bStays = false;        // it stands and will not drive off by itself
    bool bHis = false;          // it is the player, or he sits in it
    bool bFoot = false;         // it is somebody on foot
    bool bHurt = false;         // it was hit, or its driver has run off
    bool bDrives = false;       // one of the traffic
};

enum class EStep : uint8 { None, Waits, Passes, Returns };

// What he is about, from one look to the next.
struct FPlan
{
    float Gape = 1.e6f, GapeUntil = -1.f;       // an accident near his way: no faster than that, until then
    EStep Step = EStep::None;
    bool bFoot = false, bHim = false;   // it is somebody on foot; it is the player, or the car he sits in
    bool bFree = false;                 // as things stand he need not stop for it
    uint32 What = 0;                    // the number of what stands there
    int32 Stop = INDEX_NONE;            // the corner he was on his way to: in the next street all this is worth nothing
    FVector2D Near = FVector2D::ZeroVector, Far = FVector2D::ZeroVector;     // its two ends, on his line
    float Side = 0.f;                   // so far off his line he passes it
    float Pace = 0.f;                   // and no faster than this
    float StopAt = 0.f;                 // so far before it he waits
    float Swing = 0.f;                  // and so much room he needs to get his nose past it
    float Need = 0.f;                   // seconds he gives it to move off by itself
    float Stood = 0.f;                  // seconds he has stood for it
    float Tight = 0.f;                  // seconds he has not got round its corner
    float NextLook = 0.f, Until = 0.f, NextBack = 0.f;
    FVector2D Foot = FVector2D::ZeroVector;     // somebody on foot who is in his way or will be; till when that is so
    float FootUntil = -1.f, FootGoes = 0.f;
    bool bFootMan = false, bFootLies = false;   // it is a person who does not walk; and he lies there, for whom no horn is any use
    float FootStood = 0.f;                      // seconds he has stood for him and has no way round, as at a corner
    float Shy = 0.f, ShyPace = 1.e6f, ShyUntil = -1.f;      // somebody comes at him who needs a part of his lane: so far he keeps to the right, and no faster
    float TracksClear = 1.e6f;                 // from his flank to its near side, at the last look: less than nothing while he is in its way
    bool bTracks = false, bFits = false;        // it is a crawler: over in one go, and no stop with the tail still out; and there is room for both
    bool bFull = false;                         // it fills his lane: he goes to the side, and stands when it is there
    bool bHorn = false;                 // and he lets him know
    float LetsTill = -1.f, NextLet = 0.f;       // he stops for one who has waited long behind something on the other side, till then; and not again before that
    float FullSince = -1.f;                     // or because he would only stand beside that place, in the way of those who want round it
    uint32 Lets = 0;                            // the number of that one: once he brakes for it he stays with that
};

// The speed from which he can still stop so far on.
inline double StopsIn(double Room, double Slow, double Goes = 0.) { return FMath::Sqrt(Goes * Goes + 2. * Slow * FMath::Max(0., Room)); }

// To get so far to the side he needs so much road, and that at a walk.
inline constexpr double SwingPace = 240.;
inline double SlowTill(double Off) { return FMath::Max(0., FMath::Abs(Off) - 40.) * 2.4; }

// May he leave his line by Side and pass Thing: nobody comes at him who would be there before he is back, nobody overtakes him, there is room for him behind it.
// Beside: how far off it he is already. Own: half his length and width. Berth: cm that have to be between his flank and theirs.
inline bool IsFree(const TArray<FOther, TInlineAllocator<32>>& Others, const FSpan& Thing, double Side, double Beside, const FVector2D& Own, double Speed, double Pace, double Berth)
{
    // Out he comes slowly if he has far to go to the side, and back to his line it takes him a stretch, too.
    const double Drives = FMath::Clamp(Speed * .9, 380., FMath::Max(380., Pace)), Out = FMath::Min(SlowTill(Side - Beside), FMath::Max(0., Thing.From - Own.X)), Back = FMath::Abs(Side) * 1.5;
    const double Seconds = (Thing.To + Own.X + 350. + Back) / Drives + Out * (1. / SwingPace - 1. / Drives) + (Speed < 200. ? 1. : .3);
    for (const FOther& O : Others)
    {
        const FSpan& S = O.Span;
        const bool bInLane = S.Meets(0., Own.Y + 10.);
        if (bInLane && O.Goes > -60.)
        {
            // Others in his own lane beyond it: he needs a gap to get back in.
            if (S.To > Thing.To + 20. && S.From < Thing.To + 2. * Own.X + 450. && O.Goes < 250.) return false;
            continue;
        }
        if (!S.Meets(Side, Own.Y + Berth)) continue;
        if (O.Goes < -60.)
        {
            if (S.To > -Own.X && S.From + O.Goes * Seconds < Thing.To + 250. + Back) return false;
        }
        else if (O.Goes < 60.)
        {
            if (S.To > Own.X * .5 && S.From < Thing.To + 2. * Own.X + 300.) return false;
        }
        else if (S.To < Own.X) { if (O.Goes > Speed + 50. && S.To + (O.Goes - Speed) * 2.5 > -Own.X - 200.) return false; }
        else if (S.From - Own.X < 250.) return false;
    }
    return true;
}

// One that stands, and the one he waits for.
struct FWaits
{
    uint32 Id = 0, For = 0;
    float Still = 0.f;
    bool bCanBack = false;      // there is room behind him
    bool bAtLine = false;       // he gives way only, and has nothing before his nose
};

// Those that wait for each other in a ring, if All[First] is one of them.
inline bool RingOf(const TArray<FWaits>& All, int32 First, TArray<int32, TInlineAllocator<12>>& Out)
{
    Out.Reset();
    for (int32 At = First; Out.Num() < 12;)
    {
        Out.Add(At);
        int32 Next = INDEX_NONE;
        for (int32 I = 0; I < All.Num() && Next == INDEX_NONE; ++I) if (All[I].Id == All[At].For) Next = I;
        if (Next == INDEX_NONE) return false;
        if (Next == First) return true;
        for (const int32 Was : Out) if (Was == Next) return false;     // a ring, but he only waits before it
        At = Next;
    }
    return false;
}

// Which of the ring gives in: he who stands at a line drives on, since nothing is before him; else he who has room behind him backs. The one who has waited longest first.
inline int32 GivesIn(const TArray<FWaits>& All, const TArray<int32, TInlineAllocator<12>>& Ring)
{
    int32 Best = INDEX_NONE;
    const auto Rank = [&All](int32 I) { return (All[I].bAtLine ? 2000.f : All[I].bCanBack ? 1000.f : 0.f) + All[I].Still; };
    for (const int32 I : Ring) if ((All[I].bAtLine || All[I].bCanBack) && (Best == INDEX_NONE || Rank(I) > Rank(Best))) Best = I;
    return Best;
}
}
