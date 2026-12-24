#pragma once

#include "CoreMinimal.h"

class ACharacter;
class UMaterialInstanceDynamic;
class UObject;
class UStaticMesh;
class UStaticMeshComponent;

// The things people hold: a cup, an ice cream, a newspaper, a camera, a tray, a guitar, an umbrella; and the open case of the guitar on the ground before a musician. Each is put together from a few of the engine's plain shapes.
enum class EPalmProp : uint8 { None, Cup, IceCream, Paper, Camera, Tray, Guitar, Umbrella, Case, Count };

// The shapes and the paints, once for all. Whoever has the shop keeps what Open put into Kept alive.
struct FPalmPropShop
{
    TArray<UStaticMesh*> Shapes;
    TArray<UMaterialInstanceDynamic*> Paints;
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
    int32 InUse = 0;
    bool bShown = false;
};
