#pragma once

#include "CoreMinimal.h"
#include "PalmTiny.h"
#include "Async/Future.h"
#include "Subsystems/WorldSubsystem.h"
#include "UObject/StrongObjectPtr.h"
#include "PalmCarJewel.generated.h"

class APalmVehicle;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;
class UTexture2D;

// What the Calima R lacks from a step away. Its lamps were flat plates of one colour: now there is a cover, a frame that has a thickness, and behind it a dark case with
// projectors, cups and a bar of light. Its brakes were a comb of holes and a plain red lump, the one behind on the left the wrong way round: now a drilled ring with air between
// two plates turns with the wheel, and a caliper with pads and pins stands still. Between the rim and the rubber there is a gap, and the tyre has letters.
// All of it is hung on the car (Resources/PalmDetail/Arcade/CalimaJewel.pht, from Tools/Vehicles/calima_jewel.py); of the model nothing is changed, only the plates it
// stands for are not drawn meanwhile. The lamps go by the same signals as before: the tail of PalmCalima::Drive and UPalmCarSignals::ShowsBrake.
//   palm.CarJewel 0            the car as it was; .Head, .Tail, .Brakes and .Wheels one thing each, all followed while playing
//   palm.CarJewel.Status       one line in the log
UCLASS()
class GULFPROTOTYPE_API UPalmCarJewel : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual bool IsTickableWhenPaused() const override { return true; }     // it is hung up behind the black picture, and the title page is a pause
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmCarJewel, STATGROUP_Tickables); }

    FString Status() const;

private:
    enum EGroup : int32 { Head, Tail, Brakes, Wheels, Groups };
    struct FStock;                                  // what is read and painted in the background
    /** A plate of the model that is not drawn meanwhile, and what it wore. */
    struct FPlate
    {
        TWeakObjectPtr<UStaticMeshComponent> Piece;
        int32 Slot = INDEX_NONE;
        TStrongObjectPtr<UMaterialInterface> Was;
        TWeakObjectPtr<UMaterialInstanceDynamic> Gone;
    };
    struct FHung
    {
        TWeakObjectPtr<UStaticMeshComponent> Part, On;
        int32 Shape = 0;
    };
    struct FCar
    {
        TWeakObjectPtr<APalmVehicle> Car;
        TArray<FHung> Hung[Groups];
        TArray<FPlate> Plates[Groups];
        TWeakObjectPtr<UMaterialInstanceDynamic> Lit[25];       // by slot: those that shine, and the ring that the pads touch
        float Run = 0.f, Stop = 0.f, Low = 0.f;                 // how far on they are, 0 to 1
        FVector4f Told = FVector4f(-1.f, -1.f, -1.f, -1.f);
        bool bFast = false, bBurnt = false, bRuns = false, bStops = false;
    };

    bool Step();                                    // true when it is done or has to wait
    bool Build(int32 Shape);
    bool Dress(FCar& One, int32 Group);
    void Undress(FCar& One, int32 Group);
    void Hide(FCar& One, int32 Group, UStaticMeshComponent* Piece, const TCHAR* Slot);
    void Hang(FCar& One, int32 Group, UStaticMeshComponent* On, int32 Shape, bool bShadow);
    void Shine(FCar& One, float Dt, float Dark);
    void Off();
    static bool Wants(int32 Group);

    TArray<FCar> Cars;
    TSharedPtr<FStock> Stock;
    TFuture<TSharedPtr<FStock>> Reading;
    FPalmBlack Black;
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> Shapes;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInterface>> Skins;      // by slot
    UPROPERTY(Transient) TArray<TObjectPtr<UTexture2D>> Pictures;           // colour, lean and mask of the ring, and the same while it spins
    UPROPERTY(Transient) TObjectPtr<UMaterialInterface> Soot;
    float WetShown = -1.f, NightShown = -1.f, NearShown = 0.f;
    double LookAt = 0.;
    int32 Said = 0, Built = 0;
    bool bFailed = false;
};
