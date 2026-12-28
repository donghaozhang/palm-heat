#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmRain.generated.h"

class UDecalComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;
class UTexture2D;

// What one sees of the rain: the streaks, the drops on the ground, more puddles, and the rings in them. PalmWeather says how hard it rains.
// Two pieces of rain, 48 and 106 metres wide, stand round the camera and are only moved: the pattern repeats, so a step by one length shows nothing.
// The fine ones have shafts in which no drop falls, and one of them is kept round the camera: a streak a hand before the lens is as wide as a rod of glass.
// Nothing is made while playing; the meshes, the twenty puddles and the twelve pictures of the rings are made at the start and kept.
UCLASS()
class GULFPROTOTYPE_API UPalmRain : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
    virtual void Deinitialize() override;

    void Prepare(UWorld& World);
    void Step(UWorld& World, float Rain, float Wet, float Dark, float DeltaTime);
    void Hide();
    float InsideShare() const { return Inside; }        // 1 in a house, 0 under the sky; smooth
    bool UnderRoof() const { return bRoof; }
    void Spare(bool bOn) { bSpare = bOn; }              // the frames come late: the far streaks fade out and half of the puddles dry
    FString Status() const;

private:
    using FPut = TFunctionRef<void(const FVector (&Corners)[4], const FVector2f (&Spot)[4])>;
    UStaticMesh* Sew(TFunctionRef<void(FPut)> Fill);
    UStaticMesh* Make(TFunctionRef<void(TFunctionRef<void(const FVector&, const FVector&, const FVector&)>)> Fill);
    UStaticMeshComponent* Place(UStaticMesh* Mesh, const FLinearColor& Tint);
    void Shape(int32 Kind);
    void Vanish();
    FVector Stand(int32 Layer, const FVector& Camera, bool bFollow);
    void LookUp(UWorld& World, const FVector& Camera, const AActor* His, bool bAll);
    void MoveSplashes(UWorld& World, const FVector& Camera, const FVector& Ahead, const AActor* His, float Glow, float DeltaTime);
    void MovePuddles(UWorld& World, const FVector& Camera, float Wet, float DeltaTime);
    void MoveRings(UWorld& World, const FVector& Camera, float Rain, float DeltaTime);
    void DropRings();
    void PaintPictures();
    void Spin();                                            // the meshes and the parts of the finer rain
    UStaticMesh* Threads(int32 Layer);
    UStaticMesh* HaloMesh(int32 Size);
    UStaticMesh* DripMesh(int32 Phase);
    void MoveThreads(const FVector& Hangs, float Glow, float Lens, float DeltaTime);
    void TakeLamps(UWorld& World, const FVector& Camera, const FVector& Ahead, float Dark);
    void MoveHalos(const FVector& Camera, const FVector& Ahead, bool bAlone, float Rain, float Dark, float DeltaTime);
    bool Ground(UWorld& World, const FVector& Camera, const FVector& Way, TConstArrayView<double> Offs, const AActor* His, FVector& Out) const;
    void MoveDrips(UWorld& World, const FVector& Camera, const FVector& Ahead, const AActor* His, float Glow, float DeltaTime);

    UPROPERTY(Transient) TObjectPtr<AActor> Holder;
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> Meshes;
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Pieces;       // near, far, splashes
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Glows;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Softs;        // the same for the two layers of streaks, gone before they touch the lens; none if the game has no such material
    UPROPERTY(Transient) TArray<TObjectPtr<UDecalComponent>> Decals;
    UPROPERTY(Transient) TArray<TObjectPtr<UTexture2D>> Rings;
    UPROPERTY(Transient) TObjectPtr<UMaterialInterface> GlowMaterial;

    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Fine;         // the three layers, then the halos, then the drops on the ground
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> FineLooks;
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> HaloShapes;

    TArray<UStaticMesh*> Shapes[3];             // near, far, splashes: the thick ones, the fine ones, those of a downpour; Meshes keeps them alive
    struct FPuddle { FIntPoint Cell = FIntPoint(MAX_int32, 0); float Share = 0.f; bool bStreet = false; TWeakObjectPtr<UMaterialInstanceDynamic> Look; };
    TArray<FPuddle> Puddles;
    struct FRinged { TWeakObjectPtr<UMaterialInstanceDynamic> Look; TWeakObjectPtr<UTexture> Was; float NormalWas = 0.f; };
    TArray<FRinged> Ringed;
    TSharedPtr<TArray<TArray<FColor>>, ESPMode::ThreadSafe> Painted;    // by another thread, which says so in PaintDone
    TSharedPtr<TAtomic<bool>, ESPMode::ThreadSafe> PaintDone;

    double Fallen = 0.;
    FVector2D Asides[2] = {FVector2D::ZeroVector, FVector2D::ZeroVector};       // how far the fine pattern, near and far, was moved to have a shaft round the camera
    FVector CameraWas = FVector::ZeroVector, SplashAt = FVector::ZeroVector;
    float NextLook = 0.f, NextSplash = 0.f, NextGround = 0.f, NextRing = 0.f, NextRinged = 0.f;
    float Inside = 0.f, Roofed = 0.f, SplashShare = 0.f;
    bool Covered[5] = {};
    int32 LookAt = 0, CellAt = 0, RingAt = 0;
    bool bPrepared = false, bRoof = false, bSplashGround = false, bShown = false, bSpare = false;
    int32 Grain = 0;                            // which of the shapes falls now
    bool bSoft = false;
    bool bStreets = false;                      // the streets have their own water: no puddles strewn on them, and smaller rings
    float FarShare = 1.f, LensShown = 1.f;

    // Since then the rain is finer (palm.Rain.Fine, palm.Rain.Splash; 0 = the pieces of before). Three layers of threads as thin as a point of the picture: a few faint ones
    // before the lens, many behind them, a veil far off. Each hangs in a frame of its own that leans with the gusts. By themselves they are all but dark at night; round the
    // lamps near the camera there is a little rain in the colour of the lamp. A drop on the ground is a speck for a twentieth of a second and then a ring that opens; far off
    // only glints are left.
    static constexpr int32 Layers = 3, MaxHalos = 10, Phases = 4, Drips = Phases + 1, Halo0 = Layers, Drip0 = Layers + MaxHalos;
    // Rain round a lamp: the same few drops again and again, turned another way each time they are through.
    struct FHalo { TWeakObjectPtr<class ULocalLightComponent> Lamp; FVector At = FVector::ZeroVector; FLinearColor Tint = FLinearColor::Black; float Reach = 0.f, Share = 0.f, Shown = -1.f; int32 Size = INDEX_NONE; bool bWanted = false, bPlaced = false; double Yaw = 0., Gone = 0.; };
    struct FFound { double Away = 0.; TWeakObjectPtr<ULocalLightComponent> Lamp; };
    TArray<FHalo> Halos;
    TArray<FFound> Found;
    TMap<TWeakObjectPtr<ULocalLightComponent>, bool> Skies;     // whether it rains round a lamp
    FVector Eyes[Layers] = {}, HungAt = FVector::ZeroVector, DripAt[2] = {};    // where the camera is in the frame of each layer
    FTransform Falls[Phases];
    FLinearColor Shine = FLinearColor::Black, ShineNow = FLinearColor::Black, ShineShown = FLinearColor::Black;   // what the lamps give the rain round the camera
    float DripShare[2] = {}, ThreadShown[Layers] = {}, FineLens = 0.f, NextDrip = 0.f;
    double Blows = 0.;
    FQuat Leans = FQuat::Identity;
    int32 LampAt = 0, Quads = 0;
    uint32 HaloTicks = 0;
    int64 HalosMoved = 0, HalosLeft = 0;        // since palm.Rain.Rest was last turned
    bool bFine = false, bDrips = false, bDripGround[2] = {}, bRests = true;
};
