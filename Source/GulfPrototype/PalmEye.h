#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmEye.generated.h"

class APostProcessVolume;
class FPalmEyeWatch;

// The eye behind the camera. The level's volume keeps the exposure between two stops, and nearly every picture of this map is darker than the lower one
// of them: nothing ever adapted, so a street without a lamp was black and stayed black, and a blast was white for as long as it burnt.
// This reads how bright the last pictures were and holds the exposure itself, in a volume above the level's. A picture as bright as the hour usually
// is (EyeHome in the presets of DefaultPalmBeachLook.ini) gets exactly what the level gave it; a darker one is opened a part of the way, slowly, a
// brighter one is closed, quickly. So the hours look as they were graded, and in alleys, under roofs and after a flash the picture finds its way.
// It moves the two stops and not the compensation: that one also says where the local exposure begins to lift the shade, and all of the grade would shift.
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

    /** What is seen next is another hour and not this one in a new light: be adapted to it at once. */
    static void Blink(const UObject* Context);
    static FString Status(const UWorld* World);

private:
    bool Open(UWorld& World);
    void Close(const TCHAR* Why);
    bool Below(const UWorld& World);                    // what holds without this volume; false when another one above it has the say
    float Goal(float Ev, float Home, float Share) const;        // the stops a picture this bright is to be moved by
    float Glide(float Way, float Slow, float DeltaTime);        // moves Now a frame's part of the way; gives the stops it went
    void Say(UWorld& World, float DeltaTime, float Ev, float Home, float Share);

    UPROPERTY(Transient) TObjectPtr<APostProcessVolume> Lid;
    TSharedPtr<FPalmEyeWatch, ESPMode::ThreadSafe> Watch;
    bool bBegun = false, bOpen = false;
    float LevelMin = 0.f, LevelMax = 0.f, LevelBias = 0.f;
    float Now = 0.f;                                    // the stops of this moment, on the way to the goal
    float Rate = 0.f, Rest = 0.f;                       // its speed in stops a second, and what the eye was used to for the last seconds
    float LookLeft = 0.f, BlinkLeft = 0.f, CutLeft = 0.f;
    FVector WhereWas = FVector::ZeroVector, AheadWas = FVector::ForwardVector;

    // For the log.
    double SaidAt = -100.;
    float SaidNow = 0.f, GainWas = 0.f, MostStep = 0.f, Pressed = 0.f, PressedFor = 0.f;
    float Asked[4] = {};                                // the stops of the last four frames: what is read now was drawn two or three of them ago
    int32 AskedAt = 0, Hush = 0, Jumps = 0, Cuts = 0;
};
