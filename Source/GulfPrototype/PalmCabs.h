#pragma once

#include "CoreMinimal.h"
#include "PalmGuest.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmCabs.generated.h"

class APalmPed;
class APalmVehicle;

// Now and then a cab of the traffic before the camera pulls in at the kerb, somebody gets out on the right, and it drives on. One at a time.
// palm.Cabs 0: none does.
UCLASS()
class GULFPROTOTYPE_API UPalmCabs : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmCabs, STATGROUP_Tickables); }
    static UPalmCabs* Of(const UWorld* World) { return World ? World->GetSubsystem<UPalmCabs>() : nullptr; }

    /** For a look at it: the next cab that can does it. */
    void Now();

private:
    enum class EStage : uint8 { None, PullsIn, LetsOut, Waits };
    EStage Stage = EStage::None;
    TWeakObjectPtr<APalmVehicle> Cab;
    TWeakObjectPtr<APalmPed> Who;           // whose looks the passenger has; afterwards the one who walks away
    FPalmGuest Guest;
    FVector Door = FVector::ZeroVector;
    double Since = 0., Next = 0., AskedUntil = -1., FreeAt = 0.;
    bool bOut = false;

    bool Choose(const FVector& Eye, const FVector& View, bool bAsked);
    void Finish(const TCHAR* Why);
};
