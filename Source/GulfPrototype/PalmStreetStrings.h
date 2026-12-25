#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineBaseTypes.h"
#include "PalmTiny.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmStreetStrings.generated.h"

class AActor;
class APlayerCameraManager;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class UStaticMesh;

// What hangs over the streets behind the hotels, so that no two blocks look alike: bulbs in a zigzag, red and gold lanterns, coloured pennants, or neon arches
// with a light that runs down the street. The blocks are the lanes of the table PalmMapBeach_Dress.inl; without rows nothing is done.
// Every span is one copy of a mesh made here, so a whole street is a handful of parts. More meshes of each kind are for further away, where wires, bulbs and tubes
// are thinner than a dot of the picture; a long lens brings the finer ones back. palm.Strings 0 takes all of it away, palm.Strings.Far 0 only what is for further
// away, and palm.Strings.Near 0 the lens and the bulbs of glass.
UCLASS()
class GULFPROTOTYPE_API UPalmStreetStrings : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void OnWorldBeginPlay(UWorld& InWorld) override;
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual bool IsTickableWhenPaused() const override { return true; }     // it is put up behind the black picture, and the title page is a pause
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmStreetStrings, STATGROUP_Tickables); }

private:
    enum class EStage : uint8 { Waits, Shapes, Places, Hangs, Stands, Nothing };
    enum ETheme : uint8 { Bulbs, Lanterns, Pennants, Neon, Themes };
    enum EGlow : uint8 { Bulb, Red, Gold, TubeA, TubeB = TubeA + 3, Glows = TubeB + 3 };
    struct FSpan { ETheme Theme = Bulbs; int32 Block = 0, Phase = 0; FTransform At; };      // over the middle of the road, its X along the street
    struct FLight { TWeakObjectPtr<UPointLightComponent> Part; int32 Span = INDEX_NONE; float Level = 0.f; };
    struct FPart { TWeakObjectPtr<UInstancedStaticMeshComponent> Part; int32 Copy = 0; TArray<FVector> Where; };

    void Clear();
    void Plan();
    bool Raise();               // the next step; true when it is done or has to wait
    bool Shape();               // one mesh a call; true when all are made
    void Place();
    void Hang();
    void AfterCamera(UWorld* World, ELevelTick TickType, float DeltaSeconds);
    void Look(const FVector& Eye);
    float Finer(const APlayerCameraManager& Camera) const;
    void Regauge();             // from where to where each part is drawn, after the lens or palm.Strings.Far has changed
    void Shine(double Now);
    void Lights(float DeltaSeconds, double Now);

    UPROPERTY(Transient) TObjectPtr<AActor> Holder;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInterface>> Paints;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Glow;         // by copy and EGlow
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> Meshes;                    // by copy and ETheme
    FPalmBlack Black;
    TArray<FSpan> Spans;
    TArray<FLight> Lit;
    TArray<FPart> Parts;
    TArray<int32, TInlineAllocator<8>> Best;
    TArray<float> Shown;        // by copy and EGlow, how bright
    FDelegateHandle After;
    FVector Looked = FVector(1.e9);
    uint32 Seen = 0;            // which of the copies are near enough to be drawn, by bits
    float FarNow = 0.f, TimesNow = 1.f;
    EStage Stage = EStage::Waits;
    double Began = -1., ShineAt = 0., ChooseAt = 0., Seconds = 0.;
    int32 Next = 0, Refused = 0;
    float Fine = 0.f;           // how much finer the lens shows them than the one they were made for, in half doublings
    int32 Zoom = 0;             // and what they are drawn for
    bool bOld = false;          // palm.Strings.Far is 0
    bool bNear = false;         // palm.Strings.Near is 1
};
