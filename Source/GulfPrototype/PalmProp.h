#pragma once

#include "CoreMinimal.h"

class ACharacter;
class UMaterialInstanceDynamic;
class UObject;
class UStaticMesh;
class UStaticMeshComponent;

// The things people hold: a cup, an ice cream, a newspaper, a camera, a tray, a guitar, an umbrella, a telephone; and the open case of the guitar on the ground before a musician. Most are put together
// from a few of the engine's plain shapes; the cups (a mug, one to take away, a glass) and the guitar are models made here.
enum class EPalmProp : uint8 { None, Cup, IceCream, Paper, Camera, Tray, Guitar, Umbrella, Case, Phone, Count };

// The shapes and the paints, once for all. Whoever has the shop keeps what Open put into Kept alive.
struct FPalmPropShop
{
    TArray<UStaticMesh*> Shapes;
    TArray<UMaterialInstanceDynamic*> Paints;
    TArray<UStaticMesh*> Models;            // the mug, the cup to take away, the glass, the guitar; empty without the paint for them
    TArray<UMaterialInstanceDynamic*> Glazes;
    bool Open(UObject& Owner, TArray<TObjectPtr<UObject>>& Kept);
    bool IsOpen() const { return Shapes.Num() > 0; }
};

// What one of them holds. The parts are made once and used again for the next thing.
struct FPalmHeld
{
    void Give(const FPalmPropShop& Shop, ACharacter& Body, EPalmProp Prop, int32 Which);
    /** To his hands, where the last frame's pose has them; bShow false puts it out of sight. */
    void Follow(const ACharacter& Body, bool bShow);
    void Destroy();
    EPalmProp Has() const { return Prop; }
    bool IsShown() const { return bShown; }

private:
    TArray<TWeakObjectPtr<UStaticMeshComponent>> Parts;
    FTransform At = FTransform::Identity;
    EPalmProp Prop = EPalmProp::None;
    FVector Grip = FVector::ZeroVector, GripUp = FVector::UpVector;     // in the space of the right hand: the middle of what it holds, and the way to the thumb
    int32 InUse = 0;
    bool bShown = false, bModel = false, bGrip = false, bFitted = false;       // bFitted: palm.Life.Grip when it was given to him
    void FindGrip(const ACharacter& Body);
};
