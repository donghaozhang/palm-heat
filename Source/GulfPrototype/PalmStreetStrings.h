#pragma once

#include "CoreMinimal.h"
#include "PalmTiny.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmStreetStrings.generated.h"

class AActor;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class UStaticMesh;

// What hangs over the streets behind the hotels, so that no two blocks look alike: bulbs in a zigzag, red and gold lanterns, coloured pennants, or neon arches
// with a light that runs down the street. The blocks are the lanes of the table PalmMapBeach_Dress.inl; without rows nothing is done.
// Every span is one copy of a mesh made here, so a whole street is a handful of parts. palm.Strings 0 takes them away.
UCLASS()
class GULFPROTOTYPE_API UPalmStreetStrings : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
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

    void Clear();
    void Plan();
    bool Raise();               // the next step; true when it is done or has to wait
    bool Shape();               // one mesh a call; true when all are made
    void Place();
    void Hang();
    void Shine(double Now);
    void Lights(float DeltaSeconds, double Now);

    UPROPERTY(Transient) TObjectPtr<AActor> Holder;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInterface>> Paints;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Glow;         // by EGlow
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> Meshes;                    // by ETheme
    FPalmBlack Black;
    TArray<FSpan> Spans;
    TArray<FLight> Lit;
    TArray<int32, TInlineAllocator<4>> Best;
    float Shown[Glows] = {}, FarNow = 0.f;
    EStage Stage = EStage::Waits;
    double Began = -1., ShineAt = 0., ChooseAt = 0., Seconds = 0.;
    int32 Next = 0, Refused = 0;
};
