#pragma once

#include "CoreMinimal.h"

class AActor;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class UWorld;

// Small shapes made by the program: a handful of triangles with flat sides, in a few plain colours. Birds, boats, newspaper boxes.
// Whoever makes one keeps what Make, PalmTinyPaint and PalmTinyLight return in a UPROPERTY.
struct FPalmTiny
{
    struct FTri { FVector3f P[3]; FVector2f Uv[3]; int32 Slot = 0; };
    TArray<FTri> Tris;

    void Tri(const FVector& A, const FVector& B, const FVector& C, int32 Slot);
    /** Its picture runs from A (0,0) over B (1,0) and C (1,1) to D (0,1). */
    void Quad(const FVector& A, const FVector& B, const FVector& C, const FVector& D, int32 Slot);
    void Box(const FVector& Centre, const FVector& Half, int32 Slot);
    struct FRing { float X, Z, Wide, High; };       // Wide and High from the middle
    /** A body along X from ring to ring. Both ends are closed. */
    void Loft(TConstArrayView<FRing> Rings, int32 Sides, int32 Slot);

    /** Null when there is nothing in it. Both sides: every triangle is seen from behind, too, for the plain paint is not. */
    UStaticMesh* Make(UObject* Outer, TConstArrayView<UMaterialInterface*> Slots, bool bBothSides = true) const;
};

/** Plain paint in the light of the scene; null without the game's own material. It may be used on many of a shape at once. */
UMaterialInstanceDynamic* PalmTinyPaint(UObject* Outer, const FLinearColor& Tint, float Rough = .7f);
/** The same, but it shines by itself: colour times brightness. */
UMaterialInstanceDynamic* PalmTinyLight(UObject* Outer, const FLinearColor& Glow);

/** An empty actor to hang parts on. */
AActor* PalmTinyHolder(UWorld& World);
/** Many of one shape, on that actor, that nothing bumps into. Not registered yet when bRegister is false, to set more before that. */
UInstancedStaticMeshComponent* PalmTinyMany(AActor* Holder, UStaticMesh* Mesh, bool bShadow, bool bRegister = true);

// When things are put up: as many as can be behind the black picture of the opening, where nobody sees a slow frame. What is left over, or is switched on while he
// plays, goes up a step a frame. Whoever uses it ticks in the pause, too, for the title page is one.
struct FPalmBlack
{
    bool bNow = false;          // the picture is black
    bool bGround = false;       // the map has arrived, so that there is a ground to ask for

    /** Once a tick. False while the picture fades in: then nothing is built. */
    bool Look(const UWorld* World);
    /** Calls Step until it returns true, which this returns, too, or until the frame has had its share: one step where he looks on, some milliseconds behind the black. */
    template <typename FStep> bool Build(FStep&& Step) const
    {
        const double From = FPlatformTime::Seconds();
        do { if (Step()) return true; } while (bNow && FPlatformTime::Seconds() - From < .015);
        return false;
    }

private:
    int32 Levels = -1, Calm = 0;
};

// Many of one shape that are moved every frame: write At, then Flush.
struct FPalmSwarm
{
    TWeakObjectPtr<UInstancedStaticMeshComponent> Part;
    TArray<FTransform> At;

    bool Start(AActor* Holder, UStaticMesh* Mesh, int32 Count, bool bShadow, const FVector& Where);
    void Park(int32 I);         // too small to be seen, where it is: the bounds stay as they are
    void Flush();
    void Show(bool bShow);
};
