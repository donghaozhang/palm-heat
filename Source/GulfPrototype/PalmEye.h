#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmEye.generated.h"

class APostProcessVolume;
class FPalmEyeWatch;
class UCurveFloat;

// The eye behind the camera. The level's volume allows the exposure two stops only, and nearly every picture of this map is darker than both: nothing
// adapted, so a street without a lamp was black and stayed black, and a blast was white for as long as it burnt.
// This lays a volume of its own above the level's. Its compensation curve gives a picture as bright as the hour usually is (EyeHome in the presets of
// DefaultPalmBeachLook.ini) exactly the exposure it had before; a darker one is opened a part of the way, slowly, a brighter one is closed quickly.
// So the hours look as they were graded, and between them, in alleys, lobbies and after a flash the picture finds its way as an eye does.
// The volume steps aside while one above it holds the exposure (the start of the map, a blast). palm.Eye 0 = the level's volume alone, as before.
UCLASS()
class GULFPROTOTYPE_API UPalmEye : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
    virtual void OnWorldBeginPlay(UWorld& InWorld) override;
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaTime) override;
    virtual bool IsTickable() const override { return bBegun; }
    virtual bool IsTickableWhenPaused() const override { return bBegun; }       // L works in the pause, and so does the switch
    virtual TStatId GetStatId() const override;

    /** What is seen next is another hour or another place and not this one in a new light: be adapted to it at once. */
    static void Blink(const UObject* Context);
    static FString Status(const UWorld* World);

private:
    static constexpr int32 CurveCount = 4;
    void Close(const TCHAR* Why);
    bool Open(UWorld& World);
    bool Below(const UWorld& World, float& Min, float& Max, float& Bias) const;     // what holds without this volume; false when another one above it has the say
    void Bend(float Home, float Share);                 // a new curve in place of the oldest
    void Say(UWorld& World, float DeltaTime);

    UPROPERTY(Transient) TObjectPtr<APostProcessVolume> Lid;
    UPROPERTY(Transient) TArray<TObjectPtr<UCurveFloat>> Curves;       // the renderer makes its table anew only for another curve, so they take turns

    TSharedPtr<FPalmEyeWatch, ESPMode::ThreadSafe> Watch;
    bool bBegun = false, bOpen = false;
    int32 CurveNext = 0;
    float LevelMin = 0.f, LevelMax = 0.f, LevelBias = 0.f;
    float HomeShown = -1.e6f, ShareShown = -1.f, KnobsShown = -1.f;
    float LookLeft = 0.f, BendLeft = 0.f, BlinkLeft = 0.f;

    // For the log: what the renderer measured, some frames ago.
    double SaidAt = -100.;
    float SaidGain = 0.f, GainWas = 0.f, MostStep = 0.f;
    int32 Hush = 0, Jumps = 0, Bends = 0;
    FVector EyeWas = FVector::ZeroVector;
};
