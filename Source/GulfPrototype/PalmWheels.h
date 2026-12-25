#pragma once

#include "CoreMinimal.h"
#include "PalmTiny.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmWheels.generated.h"

class APalmVehicle;
struct FPalmRoadDynamics;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;
class UTexture2D;

// The wheels of the cars near the camera, as near as the lens brings them. Those the models came with are round, grey and shut. These have letters and tread; behind the spokes one sees
// a brake that does not turn with them, dull red after a hard stop in the dark; they lie flat where they stand and bulge under what they carry. At speed the spokes give way to
// the picture of all of them at once, so none seems to turn backwards. Then the wheel is not even turned any more: it would look the same, and the blur of the film, which cannot
// deal with what spins and left the old wheels of a passing car sharp in a blurred body, takes it along with the car. The old wheels are only hidden meanwhile: what drives, hits or measures the car knows nothing of it.
//   palm.Wheels 0            every car has its own wheels, as before
//   palm.Wheels.Status       one line in the log
UCLASS()
class GULFPROTOTYPE_API UPalmWheels : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void OnWorldBeginPlay(UWorld& InWorld) override;
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual bool IsTickableWhenPaused() const override { return true; }
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmWheels, STATGROUP_Tickables); }

    void Tell() const;

    /** What a car is driven by, for the other parts that have to do with its tyres. Only cars and motorcycles have a road under them. */
    static FPalmRoadDynamics& RoadOf(APalmVehicle& Car);
    static const FPalmRoadDynamics& RoadOf(const APalmVehicle& Car);

private:
    static constexpr int32 MostCars = 4;

    struct FWheel
    {
        TWeakObjectPtr<UStaticMeshComponent> Old;       // the one the model came with
        TWeakObjectPtr<UMaterialInterface> Skin;        // and what it wore: once it wears something else, the car is looked at anew
        FVector Hub = FVector::ZeroVector, Floor = FVector::ZeroVector, Up = FVector::UpVector;     // under a car nothing has moved yet: where it stood when the road was looked for
        bool bFloor = false;
        float Heat = 0.f, Angle = 0.f;                  // of the brake; how far it has turned, degrees
        bool bSmooth = false, bDisc = false;            // its coarse tread goes by too fast for single lugs, and its spokes for single spokes
        FVector At = FVector::ZeroVector;               // what its part was told last: nothing is said twice
        FQuat Lies = FQuat::Identity;
        float Told[12] = {};
        bool bTold = false;
    };
    struct FCar
    {
        TWeakObjectPtr<APalmVehicle> Car;
        int32 Style = 0, Set = 0;                       // which wheels, and which four of those that are ready
        float Hidden = 1.f;                             // 1: nothing of the new ones is to be seen yet
        bool bGoes = false, bSwapped = false;           // on its way back; the old ones are hidden
        float Away = 0.f;
        FWheel Wheels[4];
    };
    TArray<FCar> Near;

    struct FMade;                                       // what the background makes: shapes and pictures
    TSharedPtr<FMade> Made;
    FPalmBlack Black;
    int32 Step = 0;
    bool bReady = false, bFailed = false;
    double LookAt = 0.;
    FVector EyeWas = FVector::ZeroVector;
    float Frame = 1.f / 60.f;                           // seconds, smooth
    float UpMs = 0.f, UpMost = 0.f;                     // of the game's own thread: all steps together, and the longest

    UPROPERTY(Transient) TObjectPtr<AActor> Box;        // what is hung on a car counts as a part of it elsewhere
    UPROPERTY(Transient) TObjectPtr<UMaterialInterface> Base;
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> Shapes;            // by style
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> Grips;
    UPROPERTY(Transient) TArray<TObjectPtr<UTexture2D>> Pictures;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Skins;        // by style, and after them the same with black letters
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Rolling;          // four for each car
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Held;             // the calipers

    static int32 StyleOf(const APalmVehicle& V);
    bool Build();
    void Choose(bool bCut);
    void Begin(FCar& Entry, APalmVehicle& V, bool bCut);
    bool Draw(FCar& Entry, float Dt, float Wet);        // false: it cannot have them any longer
    void Back(FCar& Entry);                             // the old ones show again
    void Clear(FCar& Entry);                            // and the new ones are gone
    void Off();
};
