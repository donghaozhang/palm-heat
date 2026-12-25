#pragma once

#include "CoreMinimal.h"
#include "UObject/ObjectKey.h"

class AActor;
class ULevel;
class UStaticMesh;
class UWorld;

// Where the leaves are. A hedge, a bush in a pot and the crown of a tree have no body that a ray could find, so a film camera would stand in the middle of one and
// show nothing else. This goes through the map once, a little of it every frame, and keeps them as boxes; the trunks are solid and find themselves. Once a second it
// looks at what has been put up since.
class FPalmGreens
{
public:
    /** Every frame: a tenth of a millisecond for what nobody has looked at yet, and no time at all once that is done. */
    void Look(const UWorld& World);
    /** What is asked below is about what grows round this place. */
    void Around(const FVector& Where);

    /** It is in the leaves, or closer to them than that. */
    bool In(const FVector& Eye, double Closer) const;
    /** How much of somebody there the leaves between hide: 1, or more, and he is not to be seen. What he stands in himself does not count. */
    float Hide(const FVector& Eye, const FVector& Heart) const;
    /** There is something of a plant on the way. */
    bool Touch(const FVector& From, const FVector& To) const;
    /** Which part of a picture they take that are no further off than that, 0 to 1. Looks: the way it looks; Across: half of what it shows from side to side, for every cm of the way. */
    float Veil(const FVector& Eye, const FVector& Looks, double Across, double Far) const;
    /** Which part of the way from him to there is free of them. */
    double Free(const FVector& Heart, const FVector& To) const;

private:
    struct FKind { FVector3f Middle, Half; float Thick = 0.f; };                // the leaves of one mesh as it was made; so many cm of them hide what is behind
    struct FPlant { FVector3f At, Half; float Cos = 1.f, Sin = 0.f, Thick = 0.f, Reach = 0.f; };

    const FKind* Of(const UStaticMesh& Mesh);
    void Take(const AActor& Actor);
    void Put(const FKind& Kind, const FTransform& There);
    /** From which part of the way to which it goes through that one. */
    static bool Cross(const FPlant& Plant, const FVector3f& From, const FVector3f& Way, float Closer, float& OutIn, float& OutOut);

    TMap<FObjectKey, int32> KindOf;
    TArray<FKind> Kinds;
    TArray<FPlant> All, Near;
    TSet<FName> Known;                      // the levels by the names of their packages: one that goes and comes again has the same plants
    TArray<TWeakObjectPtr<ULevel>> Levels;
    int32 LevelAt = 0, ActorAt = 0, Listed = 0;
    int32 Always = 0;                       // so many in the list of the level that is there from the beginning have been looked at; what is made while he plays comes after them
    uint32 Frames = 0, Worked = 0;
    double Spent = 0.;
    FVector NearAt = FVector(1.e9);
};
