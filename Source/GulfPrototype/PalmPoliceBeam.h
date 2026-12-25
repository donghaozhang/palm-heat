#pragma once

#include "CoreMinimal.h"

class AActor;
class APalmVehicle;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;
class UWorld;

/** What one sees of such a light from afar is the air in it: a strip from the lamp to where it ends, wider and wider, that turns to whoever looks. */
struct FPalmPoliceShaft
{
    /** Near: whatever of it is so near to the eye fades, in centimetres. Without its material there is none. */
    void Make(AActor& Holder, float Near);
    bool IsMade() const { return Part.IsValid(); }
    /** Wide: from its middle to its edge, where it ends. */
    void Show(const UWorld& World, const FVector& Camera, const FVector& From, const FVector& Way, double Long, double Wide, float Glow);
    void Hide();

private:
    TWeakObjectPtr<UStaticMeshComponent> Part;
    TWeakObjectPtr<UMaterialInstanceDynamic> Look;
    float Shown = 0.f, Drops = 0.f;
};

/**
 * The lamp beside the windscreen of a police car, which somebody inside turns by hand. In the dark, while they look for him, it goes to and fro over house fronts and into
 * passages, first of all where he was last seen; when he is found and stands there on foot it is on him. Two cars at the most, the nearest ones, and no shadows: each reaches
 * only as far as the first wall or car in its way. palm.Police.Beam 0: there is none (as before).
 */
struct FPalmPoliceBeam
{
    /** Each frame, with the police cars that are on the street. */
    static void Tick(UWorld& World, TConstArrayView<APalmVehicle*> Cars);
};
