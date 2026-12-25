#pragma once

#include "CoreMinimal.h"

class ACharacter;
class UMaterialInstanceDynamic;
class UObject;
class UStaticMesh;
class UStaticMeshComponent;

// The things people hold: a cup, an ice cream, a newspaper, a camera, a tray, a guitar, an umbrella, a telephone; and the open case of the guitar on the ground before a musician. Most are put together
// from a few of the engine's plain shapes; the cups (a mug, one to take away, a glass), the guitar and the umbrella are models made here.
enum class EPalmProp : uint8 { None, Cup, IceCream, Paper, Camera, Tray, Guitar, Umbrella, Case, Phone, Count };

// The shapes and the paints, once for all. Whoever has the shop keeps what Open put into Kept alive.
struct FPalmPropShop
{
    TArray<UStaticMesh*> Shapes;
    TArray<UMaterialInstanceDynamic*> Paints;
    TArray<UStaticMesh*> Models;            // the mug, the cup to take away, the glass, the guitar, an umbrella's stick and its cloth, of one colour or two; empty without the paint for them
    TArray<UMaterialInstanceDynamic*> Glazes;
    bool Open(UObject& Owner, TArray<TObjectPtr<UObject>>& Kept);
    bool IsOpen() const { return Shapes.Num() > 0; }
};

// What one of them holds. The parts are made once and used again for the next thing.
struct FPalmHeld
{
    void Give(const FPalmPropShop& Shop, ACharacter& Body, EPalmProp Prop, int32 Which);
    /** To his hands, where the last frame's pose has them; bShow false puts it out of sight. bPutBy: he has it with him and does not need it just now, the newspaper folded in one hand, the camera before his chest. */
    void Follow(const ACharacter& Body, bool bShow, bool bPutBy = false);
    /** It slips out of his hands, to the ground or onto the table before him, and stays there until he has it in his hands again. False: this is nothing to lose. */
    bool Drop(const ACharacter& Body);
    void Destroy();
    EPalmProp Has() const { return Prop; }
    bool IsShown() const { return bShown; }
    bool IsDropped() const { return bDropped; }
    bool IsRolled() const { return Away >= 1.f; }       // the umbrella: closed again, and he may put it away
    double DroppedAt() const { return FellAt; }
    FVector Lies() const { return Falls.Num() ? Falls[0].To.GetLocation() : At.GetLocation(); }
    /** palm.Life.Canopy: an umbrella is to be seen from farther off than the small things. */
    static bool HasCanopy();
    /** palm.Life.Drops */
    static bool Keeps();
    static bool CanPutBy(EPalmProp Which) { return Which == EPalmProp::Paper || Which == EPalmProp::Camera; }

private:
    struct FFall { FTransform From, To; double Took = .4; };
    TArray<TWeakObjectPtr<UStaticMeshComponent>> Parts;
    TArray<FFall> Falls;                    // of the whole thing; a tray and each cup on it for themselves
    FTransform At = FTransform::Identity;
    double FellAt = -1.e6, RaisedAt = -1.e6;
    float Away = 0.f;                       // 0 in use, 1 put by
    bool bDropped = false, bLies = false, bRolled = false;
    void Place(const FTransform& Goal);
    void Sling(const ACharacter& Body, const FTransform& Guitar, bool bShow);
    void Fall(double Now);
    EPalmProp Prop = EPalmProp::None;
    FVector Grip = FVector::ZeroVector, GripUp = FVector::UpVector;     // in the space of the right hand: the middle of what it holds, and the way to the thumb
    int32 InUse = 0;
    bool bShown = false, bModel = false, bGrip = false, bFitted = false, bCanopy = false;       // the last two: palm.Life.Grip and palm.Life.Canopy when it was given to him
    void FindGrip(const ACharacter& Body);
};
