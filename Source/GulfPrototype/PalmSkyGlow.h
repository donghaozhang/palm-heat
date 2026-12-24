#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmSkyGlow.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;

// Light painted over the picture of the sky. The picture has one brightness and no colour to set; these are thin shells of light seven kilometres
// round the camera: the glow along the horizon round the sun, a bright rim just over the horizon, a belt of colour all the way round, the upper sky, the halo and the disc of the sun, stars, a moon, and thin clouds lit from below. The presets of
// DefaultPalmBeachLook.ini name their colours, PalmMapBeachLook mixes them by the hour, PalmWeather calls Step. Buildings hide them as they hide the sky.
// Also the lightning: five bolts made at the start, of which one is shown for a fifth of a second, and how bright the flash is.
// Nothing casts light here, and nothing is made while playing. palm.Weather.SkyGlow 0 and palm.Weather.Thunder 0 are as before.
UCLASS()
class GULFPROTOTYPE_API UPalmSkyGlow : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
    virtual void Deinitialize() override;

    void Prepare(UWorld& World);
    void Step(UWorld& World);                      // the colours and the place of the shells
    float Storm(UWorld& World, float Rain, float Dark, float DeltaTime);        // strikes now and then in the rain after sunset; how bright the flash is, 0 to 1
    void Strike(UWorld& World);
    void Hide();
    FString Status() const;
    static bool Paints(const UWorld* World);        // the shells are made and not switched off

private:
    static constexpr int32 ShellCount = 11;
    UStaticMeshComponent* Place(UStaticMesh* Mesh, int32 Priority);
    void HideShells();
    void Paint(int32 Which, const FLinearColor& Colour);

    UPROPERTY(Transient) TObjectPtr<AActor> Holder;
    UPROPERTY(Transient) TObjectPtr<AActor> BoltHolder;
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> Meshes;
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Shells;       // round the sun, belt, halo, disc, upper sky, stars, moon, its halo, clouds, low sky, veil
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Bolts;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Glows;    // of the shells, then of the bolts
    UPROPERTY(Transient) TObjectPtr<UMaterialInterface> GlowMaterial;

    TWeakObjectPtr<UStaticMeshComponent> Dome;      // of the map: drawn before everything else that lets light through, while the shells are shown
    int32 DomeWas = 0;
    FLinearColor Shown[ShellCount] = {};
    float YawShown = -1.e6f, DriftShown = -1.e6f, UpShown = -1.e6f, MoonShown = -1.e6f;
    bool bPrepared = false, bShown = false;

    float FlashAge = -1.f, NextStrike = 6.f, Flash = 0.f;       // FlashAge below 0: none now
    int32 BoltOn = INDEX_NONE, Strikes = 0;
};
