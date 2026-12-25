#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmLampContact.generated.h"

class ULocalLightComponent;
class UWorld;

/** What a lamp gives at a place, in the renderer's units; a street lamp some 1 below it. */
float PalmLampGives(const ULocalLightComponent& Light, const FVector& At);

// The map's lamps are drawn without shadows, all 800 of them with shadows would be far too slow. So at night, when they are most of the light there is, people
// and cars stood on the street like paper on glass. The few lamps that light the place the camera looks at get the short shadow that the renderer finds in the
// picture itself, a step long, where a shoe or a tyre meets the ground. No shadow map is made for it: a lamp whose shadows have a resolution of 0 has none.
UCLASS()
class GULFPROTOTYPE_API UPalmLampContact : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override;

    /** One line: how many lamps have it now, and how often they changed. */
    FString Status() const;

private:
    // The lamp as it was found, to be given back like that.
    struct FHeld
    {
        TWeakObjectPtr<ULocalLightComponent> Light;
        float OwnLength = 0.f, OwnDeep = 1.f, OwnResolution = 1.f;
        float Deep = 0.f, Goal = 0.f;
        bool bOwnShadows = false, bOwnDynamic = true, bOwnInWorld = false;
    };

    struct FPick { float Gives = 0.f; TWeakObjectPtr<ULocalLightComponent> Light; };

    struct FLane { TWeakObjectPtr<ULocalLightComponent> Light; FColor Own = FColor::White; };       // a lamp behind the houses, and the colour the map gave it

    void Pale(const UWorld& World);
    void Choose(UWorld& World, int32 Want, bool bAtOnce);
    void Write(const FHeld& Lamp) const;
    static void GiveBack(const FHeld& Lamp);

    TArray<FLane> Lanes;
    float Paled = 0.f;              // how much of their colour they have lost
    int32 PaledTo = 0;              // so many of the map's lamps have been looked at for it
    TArray<FHeld> Held;
    TArray<FPick> Picks;            // the best of this round so far, the brightest first
    FVector EyeWas = FVector::ZeroVector, Near = FVector::ZeroVector, Further = FVector::ZeroVector;
    float StepWait = 0.f, Slow = 0.f, LengthWas = 0.f, Best = 0.f;
    int32 NextLamp = 0, Swaps = 0;
    bool bOn = false, bSaid = false;
};
