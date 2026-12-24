#pragma once

#include "CoreMinimal.h"
#include "PalmAutoNet.h"

class AGulfCharacter;

// On foot, with the police after him: he looks for a corner away from the road that none of them can see into, runs there through the alleys, crouches and
// waits until they give up; if they find him, on to the next one. It only says where to and what to look at: UPalmAuto presses the keys.
class FPalmAutoFlee
{
public:
    enum class EStage : uint8 { Thinks, Runs, Hides, Done, Lost };

    /** In his corner he stays where he is while one of them goes by who cannot see him. */
    bool bStill = true;
    /** There he turns round to the way he came, and holds the pistol. False: he crouches as he got there, with empty hands. */
    bool bCorner = true;

    void Begin(const AGulfCharacter& Hero, FPalmAutoNet& Net, double Clock);
    FPalmAutoWish Step(const AGulfCharacter& Hero, FPalmAutoNet& Net, double Clock);
    /** He pushes and does not get past what stands there. */
    void Stuck(const AGulfCharacter& Hero, FPalmAutoNet& Net, double Clock);
    /** What he is at does not run out in a pause. */
    void Shift(double Seconds) { BeganAt += Seconds; Since += Seconds; if (ClearAt > 0.) ClearAt += Seconds; }
    EStage At() const { return Stage; }
    /** They have seen him in his corner, so many times. */
    int32 GetMoves() const { return Moves; }
    /** They have him: he stands somewhere else all at once. */
    bool IsTaken() const { return bTaken; }
    /** He crouches there, and one of them goes by close to him. */
    bool IsPassed() const { return bPassed && Stage == EStage::Hides; }

private:
    struct FNook { int32 Node = INDEX_NONE; double Score = 0.; int32 Shut = 0; bool bSeen = false; };
    static constexpr int32 Sides = 8;

    EStage Stage = EStage::Thinks;
    TArray<FNook, TInlineAllocator<10>> Nooks;
    TArray<FVector, TInlineAllocator<8>> Eyes;              // of the police, when he began to think
    struct FSpoilt { FVector At; double Until; };
    TArray<FSpoilt> Spoilt;                                 // they know these corners
    FPalmAutoWay Way;
    int32 Goal = INDEX_NONE, Which = 0, Ray = 0, Moves = 0, Thoughts = 0;
    bool bSpread = false, bWanted = false, bTaken = false, bPassed = false, bDrew = false;
    double BeganAt = 0., Since = 0., LooksAt = 0., PeeksAt = 0., ClearAt = 0., Limit = 0.;
    float Back = 0.f, Peek = 0.f;                           // the way he came from, and where he looks just now
    FVector Was = FVector::ZeroVector;

    void Think(const AGulfCharacter& Hero, FPalmAutoNet& Net, double Clock);
    void Rate(const AGulfCharacter& Hero, const FPalmAutoNet& Net, double Clock);
    /** A few rays a frame. True: all of them are looked at. */
    bool Look(const AGulfCharacter& Hero, const FPalmAutoNet& Net);
    void Take(const AGulfCharacter& Hero, const FPalmAutoNet& Net, double Clock);
    void Spoil(const FVector& Place, double Clock) { Spoilt.Add({Place, Clock + 90.}); }
    bool IsMet(const AGulfCharacter& Hero, const FVector& To) const;
    /** One of them is close, looks his way and has nothing between; or all but stands on his feet. */
    static bool IsSpied(const AGulfCharacter& Hero);
};
