#pragma once

#include "CoreMinimal.h"
#include "PalmTiny.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmHorizon.generated.h"

class AActor;
class UMaterialInstanceDynamic;

// Boats on the water before the beach: sails, motor boats, buoys that blink, and a cruise ship far out that is a string of lights at night.
// Where the water is comes from the local table; without it there are none. palm.Horizon 0 leaves them out.
UCLASS()
class GULFPROTOTYPE_API UPalmHorizon : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual bool IsTickableWhenPaused() const override { return true; }     // it is put up behind the black picture, and the title page is a pause
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmHorizon, STATGROUP_Tickables); }

private:
    enum EPart : int32 { Sail, Motor, Liner, Buoy, SailLamps, MotorLamps, LinerLamps, BuoyLamps, PartCount };
    // Every boat goes round a long flat loop, so none ever has to turn on the spot.
    struct FBoat { FVector2D Centre, Half; double Phase = 0., Rate = 0.; float Size = 1.f; };

    void Clear();
    bool Build();
    void Move(double Now);
    void Glow(double Now);

    UPROPERTY(Transient) TObjectPtr<AActor> Holder;
    UPROPERTY(Transient) TArray<TObjectPtr<UObject>> Kept;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Lamps;     // white, warm, red, green, and the buoys' own
    FPalmBlack Black;
    FPalmSwarm Parts[PartCount];
    TArray<FBoat> Boats[3];
    double Began = -1., MoveAt = 0.;
    float LampShown = -1.f, BlinkShown = -1.f;
    int32 Step = 0;
    bool bReady = false, bFailed = false;
};
