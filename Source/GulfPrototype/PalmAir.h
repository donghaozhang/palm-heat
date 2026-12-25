#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineBaseTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmAir.generated.h"

class UExponentialHeightFogComponent;

// The air down the street. The look gave its fog so little that a tower four hundred metres away was as clear and as heavy as the hotel next door. Here every hour says
// how much of such a tower the air hides, and the fog gets the numbers that do it: clean for the first forty metres, then paler and paler towards the colour of the sky
// behind it. It thins out with the height, so the foot of a tower goes before its roof does, and the sky keeps its colours. Before sunrise a low mist lies on the beach and
// in the streets. In the rain the far houses are no more than their outlines.
// It costs nothing: the renderer draws the same fog, and nothing is added to it. The look goes on writing its own numbers, several times a second while the clock runs;
// they are read here, kept, and given back with palm.Air 0.
UCLASS()
class GULFPROTOTYPE_API UPalmAir : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void OnWorldBeginPlay(UWorld& InWorld) override;
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual bool IsTickableWhenPaused() const override { return true; }     // L turns the hours in the pause, too
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmAir, STATGROUP_Tickables); }

    /** 0 to 1: how much water hangs in the air, so that a lamp shows its beam and wears a glow. Nothing on a dry night. */
    static float Damp(const UWorld* World);
    /** The low mist of this moment, for its banks: how much of it, the colour, and the light of the sun in it. Nothing for most of the day. */
    struct FMist { float Much = 0.f, Ring = 0.f; FLinearColor Fog = FLinearColor::Black, Sun = FLinearColor::Black; };
    FMist Mist() const;
    FString Status() const;

private:
    struct FNumbers
    {
        FLinearColor Fog = FLinearColor::Black, Sun = FLinearColor::Black;
        float Low = 0.f, LowFall = 0.f, High = 0.f, HighFall = 0.f, HighUp = 0.f, Most = 0.f, Near = 0.f;      // the first of the fog's two layers is the mist here, the second the air
        float Ring = 0.f, Begins = 0.f;         // how narrow the light of the sun in it is, and from where on there is any
        bool Is(const FNumbers& Other, float Off) const;
        void Mend(const FNumbers& Shown, const FNumbers& Look);         // the look leaves some of them alone, so what stands there is still from here
    };
    struct FHaze { TWeakObjectPtr<UExponentialHeightFogComponent> Fog; FNumbers Look, Shown; double At = -1.; };

    static FNumbers Read(const UExponentialHeightFogComponent& Fog);
    static void Write(UExponentialHeightFogComponent& Fog, const FNumbers& Numbers);
    FNumbers Want(const FNumbers& Look, double Stands) const;
    void Find();
    void Lay();                 // the numbers of this moment, wherever the look or the clock has changed something
    void GiveBack(const TCHAR* Why);
    void AfterAll(UWorld* World, ELevelTick TickType, float DeltaSeconds);

    TArray<FHaze> Hazes;
    FDelegateHandle After;
    double NextFind = 0.;
    int32 Told = -1;
    bool bOn = false;
};
