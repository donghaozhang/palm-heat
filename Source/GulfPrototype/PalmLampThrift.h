#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmLampThrift.generated.h"

class ULocalLightComponent;
class UWorld;

// The map brought some 800 lamps without shadows, and the renderer draws every one of them by itself, near or far, though what most of them give is seen a street
// away at most. Here a lamp gets a distance of its own, from how far its light reaches, and fades out before it; by daylight the distances are shorter. And all
// lamps without shadows are drawn in one pass over the picture instead of one after the other. No lamp is made, moved or switched, so whoever dims them, hides
// them or looks for them finds them as before. palm.Map.LampThrift 0 gives all of it back.
UCLASS()
class GULFPROTOTYPE_API UPalmLampThrift : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    /** A lamp the map brought, once for each, when its level arrives. */
    static void Take(UWorld& World, ULocalLightComponent& Light);

    virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaTime) override;
    virtual bool IsTickable() const override { return Lamps.Num() > 0; }
    virtual bool IsTickableWhenPaused() const override { return true; }
    virtual TStatId GetStatId() const override;

    /** One line: how many lamps, how many of them near enough to be drawn, and what is switched on. */
    FString Status() const;

private:
    struct FLamp
    {
        TWeakObjectPtr<ULocalLightComponent> Light;
        float Own = 0.f, OwnFade = 0.f;         // as the map made it
        float Far = 0.f;                        // from where on it is not drawn, at night
        float OwnContact = 0.f;
        bool bOwnGlass = true, bThrifty = false;
    };

    void Set(FLamp& Lamp, bool bThrifty) const;
    void Scale(float Share);
    void Together(bool bWanted);

    TArray<FLamp> Lamps;
    bool bOn = false;
    float Shown = -1.f, Own = 1.f, Wait = 0.f, Quiet = 0.f;     // the scale of all distances that was written, and the one found
    int32 OwnTogether = -1;
    bool bSaid = false;
};
