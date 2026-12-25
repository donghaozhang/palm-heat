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
 *                    sun on the roof of an old car, beads of water in the rain. 0: the paint as it was
 *   palm.CarBody 1   on the cars next to the camera: housings and rolled edges of the wheel arches, handles that stand out, rubbing strips, tail pipes. 0: none
 * Both at once, whenever they are changed.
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
        float Seed = 0.f, Dust = 0.f, Sun = 0.f, Gloss = .06f, Wet = -1.f, Hurt = 0.f;
        bool bOwn = false, bCoated = false, bTorn = false, bBurnt = false, bTinted = false;
        // The small parts, while it is near: the body and the two doors.
        TWeakObjectPtr<UStaticMeshComponent> Parts[3];
        TWeakObjectPtr<UMaterialInstanceDynamic> Small[3], Lip;
        int32 Dressed = 0;          // how many of the three have been seen to
        bool bShades = false;       // so close that one sees the shadow of a handle
    };
    struct FReady;

    void Begin();
    void Meet(APalmVehicle& Car);
    void Wear(FOne& One, float Wet);
    void Strip(FOne& One);
    void Dress(FOne& One);
    void Undress(FOne& One);
    void Look(FOne& One, float Wet);
    void Choose();
    UTexture2D* Seams(int32 Kind);
    UStaticMesh* Shape(int32 Kind, int32 Side);

    UPROPERTY() TObjectPtr<UMaterialInterface> Paint;
    UPROPERTY() TObjectPtr<UMaterialInterface> Trim;
    UPROPERTY() TObjectPtr<UTexture2D> Noise;
    UPROPERTY() TArray<TObjectPtr<UTexture2D>> Maps;            // a car each
    UPROPERTY() TArray<TObjectPtr<UStaticMesh>> Shapes;         // three a car
    TArray<FOne> Cars;
    TArray<int32> Near;
    TSharedPtr<FReady> Ready;
    UE::Tasks::FTask Work;
    FPalmBlack Black;
    double NextLook = 0., NextCount = 0.;
    FVector Eye = FVector::ZeroVector;
    int32 Met = 0, Turn = 0, Waiting = 0, Said = 0, Most = 0;
    bool bBegun = false, bCoats = false, bTold = false;
};
