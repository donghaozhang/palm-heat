#pragma once

#include "CoreMinimal.h"
#include "PalmTyreWake.h"
#include "PalmTyreWater.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmTyre.generated.h"

class APalmVehicle;
class APawn;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UTexture2D;

// The tyres and what they run on. Once a frame every car is told how wet the road is, and whether its front or its rear wheels run through water that stands: from there on
// FPalmRoadDynamics holds less, locks its wheels, lets the tail go and floats. What the wheels throw up flies here, too, and here one reads in the log how far a stop was
// and how wide a slide.
// How wet it is says PalmCity, where the water stands says UPalmStreetWater. There is no weather of its own.
//   palm.Tyre 0              every road holds like a dry one, as before
//   palm.Tyre.Others         how much of the rain the cars feel that somebody else drives
//   palm.Tyre.Water 0        the old mist and sheets behind the wheels
//   palm.TyreWater.Depth 0   all tyres throw the same on every wet road, as before (PalmTyreDepth.h)
UCLASS()
class GULFPROTOTYPE_API UPalmTyres : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmTyres, STATGROUP_Tickables); }

    /** palm.Tyre. */
    static bool IsOn();
    /** How wet the road is for a tyre, 0 dry to 1 black with rain. 0 while palm.Tyre is 0. For whoever drives with foresight, see FPalmRoadDynamics::StopShare as well. */
    static float Wet(const UWorld* World);
    /** The new water flies: whoever drew it before leaves most of it out. */
    static bool Throws();
    /** And what each tyre throws follows from how deep it stands: near the camera nobody else is to draw a mist. */
    static bool Deep();
    /** For the roads of FPalmSkid: the track of a wheel that rolls through the wet is laid here. False: it is not, and the old lane may lie there. */
    static bool Track(const APawn& Car, int32 Corner, const FVector& Ground, const FVector& Normal, const FVector& Speed, float Dt);
    /** cm from the camera: from the first on the mist of a car thins out, at the second there is none left, and UPalmRoadSpray draws one plain piece for it. */
    static constexpr double Thins = 2200., Gone = 3600.;

private:
    struct FCar
    {
        TWeakObjectPtr<APalmVehicle> Car;
        float Pool[4] = {};                 // under each wheel
        bool bIn[4] = {};
        float Look = 0.f;                   // seconds to the next look at the water
        float Cover[4] = {}, Load[4] = {};  // the water under each wheel as UPalmStreetWater says it, and what the wheel carries
        FPalmTyreDepth::FWater Does[4];     // and what comes of it
    };
    TArray<FCar> Known;
    FPalmTyreWater Water;
    FPalmTyreWake Wake;
    FVector ToSun = FVector::ZeroVector;    // level; zero: there is none
    float NextSun = 0.f;
    struct FTold { float Since = 0.f; uint32 State = 0; FPalmTyreDepth::EDeep Deep[4] = {}; } Told;       // his wheels, as the log has them

    // One stop and one slide of the player's car, for the log.
    struct FTrial
    {
        bool bStops = false, bSlides = false;
        float Kmh = 0.f, Secs = 0.f, Locked = 0.f, Wet = 0.f, SlideKmh = 0.f, SlideSecs = 0.f, Widest = 0.f, SlideWet = 0.f;
        double Metres = 0.;
    } Trial;

    UPROPERTY(Transient) TObjectPtr<AActor> Holder;
    UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Cloud;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Skin;
    UPROPERTY(Transient) TObjectPtr<UTexture2D> Picture;
    TSharedPtr<struct FPalmTyrePicture> Paints;         // what another thread is painting
    TArray<FTransform> At;
    bool bTried = false, bOwn = false, bShown = false, bSaid = false;
    double SumMs = 0., MostMs = 0.;
    int32 Frames = 0, MostBits = 0;
    int32 Before = 0, Drawn = 0, Idle = 0;      // how many bits were in the picture a frame ago, how many frames were drawn, and how many since the last drop

    void Measure(const APalmVehicle& Car, float Dt);
    void Throw(FCar& Entry, const APalmVehicle& Car, float Wet, float Much, float Dt);
    /** 0 to 1: by night the lamps of whoever drives behind shine into what hangs behind this one. */
    float Shone(const APalmVehicle& Car) const;
    void Tell(const APalmVehicle& Car, const FCar* Entry, float Wet, float Dt);
    bool Ready();
    void Draw(float Dark);
};
