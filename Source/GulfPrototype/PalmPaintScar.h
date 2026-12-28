#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmPaintScar.generated.h"

class APalmVehicle;
class UMaterialInstanceDynamic;
class UStaticMesh;
class UStaticMeshComponent;
class UTexture2D;

/**
 * Bullets in the lacquer of the cars whose sheet metal is not bent: bare metal pressed in, the primer round it, and an uneven rim where the paint has flaked off.
 * Each mark is a small sheet of its own that is cut to the metal it lies on (PalmPaintScarShape.h) and hangs on the piece that was hit, a door for instance, so it goes
 * wherever that goes. The car itself is left alone: no triangle of it moves and none of its materials is asked for a colour or told anything.
 * The cars of the pack have holes in the metal itself (PalmDent) and get no marks from here; glass and wheels get none either.
 *   palm.PaintScar 1             as said. 0: a bullet leaves nothing in such lacquer, as before
 *   palm.PaintScar.Status        one line for each mark: where it is on its piece and in the world, and how far it is from where it was laid
 */
UCLASS()
class GULFPROTOTYPE_API UPalmPaintScar : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    /** A shot has met the hull of the car there and goes that way. What it strikes behind that is looked for beside the game; the mark comes a frame or two later. */
    static void Struck(APalmVehicle& Car, const FVector& At, const FVector& Way);
    /** As it was built. */
    static void Mend(const APalmVehicle& Car);
    static void Say(const UWorld* World);

    virtual void Tick(float DeltaTime) override;
    virtual void Deinitialize() override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmPaintScar, STATGROUP_Tickables); }
    virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }

private:
    struct FForm;
    struct FShot;
    struct FScar;
    struct FOne;
    struct FPaints;
    TSharedPtr<FForm> FormOf(UStaticMesh* Mesh);
    void Arrive(FShot& Shot);
    bool Dress();
    void Lay(FOne& One, int32 Piece);
    void Undress(FOne& One);
    void Soak();

    TArray<TSharedPtr<FForm>> Forms;
    TArray<TSharedPtr<FShot>> Shots;            // on their way
    TArray<TSharedPtr<FOne>> Cars;
    TSharedPtr<FPaints> Paints;
    UPROPERTY() TArray<TObjectPtr<UTexture2D>> Pictures;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Skin;
    float Soaked = -1.f;
    double NextLook = 0.;
    uint32 Count = 0;
    bool bFailed = false;
};
