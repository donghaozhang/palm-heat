#pragma once

#include "CoreMinimal.h"
#include "PalmMapBeachCarLamps.h"
#include "PalmTiny.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmCarBeams.generated.h"

class APalmVehicle;
class UMaterialInstanceDynamic;
class UStaticMesh;
class UStaticMeshComponent;

// Lamps in wet air. When it rains, and in the mist before sunrise, the head lamps of the nearest cars throw a beam one can see, with the drops that fall through it, and
// every lamp as far as the end of the street wears a soft glow. On a dry evening there is nothing of it, and it costs nothing.
// A beam is one thin sheet along the way the lamp shines, turned round that way so that its broad side is to the camera; it has no light of its own to cast.
UCLASS()
class GULFPROTOTYPE_API UPalmCarBeams : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual bool IsTickableWhenPaused() const override { return true; }     // it is put up behind the black picture, and a camera may fly about in the pause
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmCarBeams, STATGROUP_Tickables); }

    FString Status() const;

private:
    static constexpr int32 BeamCars = 3, GlowCars = 12;
    // One sheet of light. Beams come in twos, a car's left and its right one.
    struct FSheet
    {
        TWeakObjectPtr<APalmVehicle> Car;
        float Share = 0.f;              // it comes and goes softly
        float Shown = -1.f;             // the brightness its material has
        float Free = 1.f, Reach = 1.f;  // of a beam's length: how far it gets before something stands in its way, and how far it is drawn, which follows softly
        bool bWanted = false, bRear = false;
        int32 Eye = 0;                  // which picture it is turned to, if a film camera has the other half of the window
    };

    void Build(UWorld& World);
    void Take(TArrayView<FSheet> Of, int32 Each, int32 Most, TFunctionRef<bool(const FPalmLitCar&)> May);
    void Look(UWorld& World);           // what stands in the way of one beam
    void PlaceBeam(int32 I, const FPalmLitCar& Car, const FVector& Eye, float Power);
    void PlaceGlow(int32 I, const FPalmLitCar& Car, const FVector& Eye, float Power, float Dark, float Lens);
    void Paint(int32 I, const FLinearColor& Tint);
    bool Shine(int32 I, float Glow);    // false: nothing to be seen of it
    void Hide(const TCHAR* Why);

    UPROPERTY(Transient) TObjectPtr<AActor> Holder;
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Parts;            // the beams, then the glows
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Skins;
    UPROPERTY(Transient) TObjectPtr<UStaticMesh> Beam;
    TArray<FSheet> Sheets;              // one for each part
    TArray<FPalmLitCar> Cars;           // of this frame, the nearest first
    FPalmBlack Black;
    FVector EyeWas = FVector::ZeroVector, FilmWas = FVector::ZeroVector;
    float DropsShown = -1.f;
    int32 LookAt = 0;
    bool bBuilt = false, bNew = false, bShown = false;      // new: the material made for this is there; without it the game's round spot has to do
};
