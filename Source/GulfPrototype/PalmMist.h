#pragma once

#include "CoreMinimal.h"
#include "PalmTiny.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmMist.generated.h"

class ULightComponent;
class ULocalFogVolumeComponent;

// The mist round sunrise does not lie like a sheet over the town: there are banks of it, round and soft and as high as a man, that drift over the sand, the lawns and the
// streets, with clear air between them. They are the renderer's own local volumes of fog. Those are worked out, not drawn: there is no card whose edge could be seen, and
// what stands in one goes into it bit by bit. How thick they are and which colour they have is said by the air of that hour, see PalmAir. At all other hours there are none.
UCLASS()
class GULFPROTOTYPE_API UPalmMist : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual bool IsTickableWhenPaused() const override { return true; }     // a camera may fly about in the pause, and L turns the hours
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmMist, STATGROUP_Tickables); }

    /** Whether some of the mist lies in banks, so that there is to be less of it everywhere. */
    static bool InBanks();

private:
    static constexpr int32 Most = 28;       // the renderer takes 32 in one picture
    struct FBank
    {
        FIntPoint Cell = FIntPoint::ZeroValue;
        FVector At = FVector::ZeroVector;   // its middle, on the ground
        float Much = 1.f;                   // against the others
        float Share = 0.f, Shown = -1.f;    // it comes and goes softly; what its volume was told last
        FLinearColor Light = FLinearColor::Black;
        bool bWanted = false;
    };

    void Build(UWorld& World);
    void Choose(UWorld& World, const FVector& Eye, const FVector& Ahead, bool bCut);
    bool Ground(UWorld& World, const FIntPoint& Of, int32& Asks, double& Z);
    void Hide(const TCHAR* Why);

    UPROPERTY(Transient) TObjectPtr<AActor> Holder;
    UPROPERTY(Transient) TArray<TObjectPtr<ULocalFogVolumeComponent>> Parts;    // one for each bank
    TArray<FBank> Banks;
    TMap<FIntPoint, double> Floor;          // how high the ground is in the squares that were asked for, and very high where a house stands
    TWeakObjectPtr<const ULightComponent> Sun;
    FPalmBlack Black;
    FVector EyeWas = FVector::ZeroVector;
    double Next = 0.;
    int32 Warm = 0;
    bool bBuilt = false, bLies = false;
};
