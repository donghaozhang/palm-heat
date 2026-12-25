#pragma once

#include "CoreMinimal.h"
#include "PalmTiny.h"
#include "Subsystems/WorldSubsystem.h"
#include "Tasks/Task.h"
#include "UObject/StrongObjectPtr.h"
#include "PalmCarBody.generated.h"

class APalmVehicle;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;
class UTexture2D;
struct FPalmPackRow;

/**
 * The skin of the cars, for the camera that stands two metres away.
 *   palm.CarCoat 1   colour, flakes and a clear lacquer that mirrors the street; dark gaps round the doors, the bonnet, the boot and the filler cap; dust behind the wheels,
 *                    sun on the roof of an old car, beads of water in the rain; on some models stripes or a second colour. 0: the paint as it was
 *   palm.CarBody 1   on the cars next to the camera: housings and rolled edges of the wheel arches, handles that stand out, rubbing strips, tail pipes; further off, too, number plates
 *                    with numbers. 0: none, and blank plates
 *   palm.CarShape 1  models made of the same body get an outline of their own: a wing, louvres, wide arches, skirts, a scoop, a rack, a bar with lamps. 0: they look alike
 * All at once, whenever they are changed.
 */
UCLASS()
class GULFPROTOTYPE_API UPalmCarBody : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    void Tell() const;

    virtual void Tick(float DeltaTime) override;
    virtual void Deinitialize() override;
    virtual bool IsTickableWhenPaused() const override { return true; }
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmCarBody, STATGROUP_Tickables); }
    virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }

private:
    static constexpr int32 Kinds = 5;
    struct FCoat
    {
        TWeakObjectPtr<UStaticMeshComponent> Piece;
        int32 Slot = 0;
        TStrongObjectPtr<UMaterialInterface> Before;
        TWeakObjectPtr<UMaterialInstanceDynamic> Mine;
    };
    struct FOne
    {
        TWeakObjectPtr<APalmVehicle> Car;
        TArray<FCoat, TInlineAllocator<4>> Coats;
        int32 Kind = 0;
        float Seed = 0.f, Dust = 0.f, Sun = 0.f, Gloss = .06f, Dull = 0.f, Wet = -1.f, Sky = 0.f, Hurt = 0.f;
        bool bOwn = false, bCoated = false, bTorn = false, bTinted = false;
        bool bSooty = false, bBurnt = false;        // a blast has darkened its paint; it was so close that nothing but black is left
        // The small parts, while it is near: those of the body and of the two doors. The last is its kit, which is seen from further off.
        TWeakObjectPtr<UStaticMeshComponent> Parts[4];
        TWeakObjectPtr<UMaterialInstanceDynamic> Small[4];
        TWeakObjectPtr<UMaterialInstanceDynamic> Plain[2];      // the paint of the body without the picture on it for its small parts, without seams for the kit
        TWeakObjectPtr<UStaticMeshComponent> Plates[2];         // its number, behind and ahead
        TWeakObjectPtr<UMaterialInstanceDynamic> Sign;
        int32 Number = 0;
        bool bPlate = false;        // it should have them on now
        int32 Dressed = 0;          // how many of the three have been seen to
        int32 Kit = INDEX_NONE;     // what gives this model an outline of its own
        TSharedPtr<struct FPalmCarBent> Bent;      // its small parts, bent as the metal is that they lie on
        uint32 Shapes[4] = {};      // which shape of the metal each of them has; 0: as it was built
        bool bKit = false;          // it should have it on now
        bool bShades = false, bKitShades = false;       // so close that one sees the shadow of a handle, of a wing
    };
    struct FReady;

    void Begin();
    void Meet(APalmVehicle& Car);
    void Wear(FOne& One, float Wet);
    void Strip(FOne& One);
    bool Bolt(FOne& One, int32 Which);
    void Unbolt(FOne& One, int32 Which);
    /** Handles, strips and arches go with the metal when it is bent. */
    void Follow(FOne& One, bool bDented);
    bool Screw(FOne& One);
    void Unscrew(FOne& One);
    void Undress(FOne& One, bool bAll);
    void Look(FOne& One, float Wet);
    void Choose();
    UTexture2D* Seams(int32 Kind);
    UStaticMesh* Shape(int32 Kind, int32 Side);
    UStaticMesh* KitShape(int32 Kit);
    UStaticMesh* PlateShape(int32 Kind, bool bAhead);
    UTexture2D* Picture(int32 Number);

    UPROPERTY() TObjectPtr<UMaterialInterface> Paint;
    UPROPERTY() TObjectPtr<UMaterialInterface> Trim;
    UPROPERTY() TObjectPtr<UTexture2D> Noise;
    UPROPERTY() TArray<TObjectPtr<UTexture2D>> Maps;            // a car each
    UPROPERTY() TArray<TObjectPtr<UStaticMesh>> Shapes;         // three a car
    UPROPERTY() TArray<TObjectPtr<UStaticMesh>> KitShapes;
    UPROPERTY() TArray<TObjectPtr<UStaticMesh>> PlateShapes;    // two a car
    UPROPERTY() TArray<TObjectPtr<UTexture2D>> Pictures;        // of the plates
    TArray<FOne> Cars;
    TArray<int32> Near;
    TSharedPtr<FReady> Ready;
    UE::Tasks::FTask Work, Stamping;
    FPalmBlack Black;
    double NextLook = 0., NextCount = 0.;
    FVector Eye = FVector::ZeroVector;
    float Dull = 0.f;       // what the night takes from the lacquer
    float Sky = 0.f;        // how much of the day the flanks mirror
    int32 Met = 0, Turn = 0, Waiting = 0, Said = 0, Most = 0, Signed = 0;
    bool bBegun = false, bCoats = false, bTold = false;
};
