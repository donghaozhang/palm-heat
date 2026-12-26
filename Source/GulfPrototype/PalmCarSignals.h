#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmCarSignals.generated.h"

class APalmVehicle;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;

class UPoseableMeshComponent;
class USceneComponent;

/** What the parts of a car look like just now, for the pictures from close by (PalmCarCloseUp.h). */
struct FPalmCarLook
{
    UStaticMeshComponent* Pieces[3] = {};       // the body, the left door, the right door
    USceneComponent* Root = nullptr;
    UPoseableMeshComponent* Rider = nullptr;    // he himself at the wheel; none when he is not in it
    float Steer = 0.f, Speed = 0.f, Throttle = 0.f;     // radians to the right, cm a second, -1 to 1
    bool bDriven = false;                       // somebody is at the wheel, and it runs
    bool bBoards = false;                       // he gets in or out
    bool bDented = false;                       // its materials move the metal
};

// Brake lamps, reversing lamps, indicators and hazard lamps of the cars near the camera and of his own. The lamps of the cars have the first two in their
// materials; the indicators, and a glow round the brake lamps, are small cards out of one box, which are not parts of the cars. palm.CarSignals 0: none.
UCLASS()
class GULFPROTOTYPE_API UPalmCarSignals : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void OnWorldBeginPlay(UWorld& InWorld) override;
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmCarSignals, STATGROUP_Tickables); }

    static FPalmCarLook LookOf(const APalmVehicle& Car);

    /** The held brake signal used by the traffic lamps, including a quick jab at the pedal. */
    bool ShowsBrake(const APalmVehicle& Car) const;

    /** One line in the log: how many cars it minds and what they show. */
    void Tell() const;

private:
    struct FCar
    {
        TWeakObjectPtr<APalmVehicle> Car;
        TArray<TWeakObjectPtr<UMaterialInstanceDynamic>, TInlineAllocator<2>> Lamps;
        float Front = 230.f, Rear = -230.f, Middle = 0.f, Side = 55.f, HeadUp = 60.f, TailUp = 70.f;        // where the lamps are, in the space of the model
        FVector Tail = FVector(-230., 55., 70.), TurnAhead = FVector(230., 64., 54.), TurnBehind = FVector(-230., 70., 67.);     // those on its right, y from Middle on
        bool bLens = false;                 // these are its lenses themselves (PalmLampPlaces.h)
        float Stop = 0.f, Back = 0.f;       // as the material has them now
        double BrakeUntil = -1., TurnUntil = -1., BlinkFrom = 0.;
        int8 Turn = 0;                      // -1 left, 1 right, 2 both
        int8 Shone = 0;                     // the same of the lamps that are on or just go out,
        float Flash = 0.f;                  // and how far on they are, 0 to 1
        int8 Means = 0;                     // he holds the wheel of his own car over to that side,
        double MeansAt = 0.;                // since then
        bool bBrakes = false, bBacks = false;
        TWeakObjectPtr<UMaterialInstanceDynamic> Sign;      // on the roof of a cab
        float SignShown = 0.f, SignOwn = 0.f;               // as it has it now, and as it came
        bool bOwnBeam = false;              // a real light burns on it already (PalmMapBeachCarLamps.cpp gives the nearest few one)
        float Beam = 0.f, Rise = 0.f, RiseTo = 0.f;         // how far its light on the road has come on, and how much higher the road is where that lies
    };
    TArray<FCar> Near;                      // the nearest first
    double LookAt = 0.;
    TSet<FString> Said;

    // One box for all cards: what is hung on a car counts as a part of it elsewhere.
    UPROPERTY(Transient) TObjectPtr<AActor> Box;
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Ambers;
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Reds;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Amber;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Red;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Fine;         // for the indicators in place of Amber: a lens and a faint haze, no ball
    bool bFine = false;                     // the cards have it on
    float AmberShown = -1.f, FineShown = -1.f, RedShown = -1.f, GlowOwn = 1.f;
    int32 AmbersOut = 0, RedsOut = 0;
    bool bLenses = false;                   // as palm.LampPlaces was when the cards got their colours
    // The glow round his own brake lamps: he looks at them from a few metres away, where the one of the others is a white ball.
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Owns;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> OwnRed;
    float OwnShown = -1.f;
    int32 OwnsOut = 0;
    // What its head lamps and its brake lamps throw on the road in the dark.
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Pools;
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Blushes;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Pool;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Blush;
    float PoolShown = -1.f, BlushShown = -1.f;
    int32 PoolsOut = 0, BlushesOut = 0;
    FVector EyeWas = FVector::ZeroVector;
    bool bSpare = false;                    // the frames come late: half of the light on the road

    bool OpenBox();
    void Choose(const FVector& Eye, const APalmVehicle* His, double Now);
    void Meet(FCar& Entry, APalmVehicle& V);
    void Light(FCar& Entry, float Stop, float Back);
    void Dye(bool bInLenses);
    void Put(TArray<TObjectPtr<UStaticMeshComponent>>& Cards, int32& Used, const APalmVehicle& V, const FVector& Place, bool bAhead, const FVector& Eye, float Size);
    void Lay(TArray<TObjectPtr<UStaticMeshComponent>>& Cards, int32& Used, const APalmVehicle& V, double From, double Middle, double Rise, double Long, double Wide);
    void Off();
};
