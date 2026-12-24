#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmFaceLight.generated.h"

class UPointLightComponent;
class UPrimitiveComponent;

// Against a low sun or a bright shop window faces are black. One weak light without a shadow goes with the camera, a little above it and to one side, and shines on
// nothing but the people within fifteen metres. At night half of it is left: palm.FaceLight.Night. palm.FaceLight 0 puts it out for good. palm.FaceLight.Near makes it a lamp
// with a size, so that it leaves a spark in the eyes, and shows it the player too while a film camera looks at him.
UCLASS()
class GULFPROTOTYPE_API UPalmFaceLight : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void Tick(float DeltaSeconds) override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmFaceLight, STATGROUP_Tickables); }

private:
    UPROPERTY(Transient) TObjectPtr<AActor> Holder;
    UPROPERTY(Transient) TObjectPtr<UPointLightComponent> Light;
    TArray<TWeakObjectPtr<UPrimitiveComponent>> Marked;     // told to mind this light
    TArray<TWeakObjectPtr<UPrimitiveComponent>> HeroMarked; // the player's, only while he is filmed
    double NextLook = 0.;
    float Shines = 0.f;
    bool bAnybody = false, bNear = false, bHero = false;

    void Off();
    void MindHero(bool bMinds);
};
