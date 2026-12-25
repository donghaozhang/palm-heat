#pragma once

#include "CoreMinimal.h"

class APalmVehicle;
class UWorld;

/**
 * What the police take to be true of him: where he is, which way he goes and how fast, and whether he drives. As long as one of them has him in view that is how it is. From
 * the moment on in which none of them does they reckon on from what was seen last, for little more than a second and no farther than the first wall; there it stays until
 * somebody sees him again. Whoever of the police wants to know where he is asks here, and never him.
 *
 * The two in a police car have eyes of their own: far ahead of them, near beside and behind them. Walls, cars and vans hide him; a lamp post, a trunk or somebody who walks by does not.
 *
 * palm.Police.Belief 0: the cars know where he is for three seconds after everybody has lost him, and look through whatever drives there (as before).
 */
struct FPalmBelief
{
    enum class EHow : uint8 { Nobody, Sees, Reckons, Remembers };       // Nobody: they do not look for him

    EHow How = EHow::Nobody;
    bool bDrives = false;                       // he sat in a car when he was seen last
    FVector At = FVector::ZeroVector;           // where they think he is
    FVector Last = FVector::ZeroVector;         // where he was seen last
    FVector Way = FVector::ForwardVector;       // which way he, or his car, faced then
    FVector Goes = FVector::ZeroVector;         // and how fast he went; nothing any more once they only remember
    FVector Went = FVector::ZeroVector;         // that way he went when he was seen last, or nothing if he stood
    double Turns = 0.;                          // his car, radians a second
    double Since = 0.;                          // so many seconds nobody has seen him
    double Stands = 0.;                         // and so many he has not moved, as far as they know

    bool Lost() const { return How == EHow::Remembers; }

    static bool On();
    /** How things stand. Brought up to date once in each frame, by whoever asks first. */
    static const FPalmBelief& Of(const UWorld& World);
    /** Each frame: one of these cars at the most looks out for him. */
    static void Eyes(UWorld& World, TConstArrayView<APalmVehicle*> Cars);
    /** For the log: what somebody does because of it, whether he sees him or goes by memory, and by how much that is out. */
    static void Note(const UWorld& World, const TCHAR* What, int32 Who);
};
