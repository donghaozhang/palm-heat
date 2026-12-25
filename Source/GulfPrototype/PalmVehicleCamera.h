#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "UObject/Object.h"
#include "PalmVehicleCamera.generated.h"

class APalmVehicle;
class UPoseableMeshComponent;

/** What a film camera close to a car has to know of it: where its wheels are, and what its driver is about to do. */
struct FPalmCarStance
{
    double Front = 130., Rear = -130., Radius = 33.;    // cm: where its axles are, along the car from its middle; of a wheel
    float SteerRate = 0.f;                              // degrees a second that its front wheels ask for: known before it turns
    float Bounce = 0.f;                                 // cm: where the front ones stand on their springs
    int32 Blows = 0;                                    // so often it has run into something; the last time:
    double BlowAt = -100.;                              // when, by the clock of the world
    float BlowKmh = 0.f, BlowSide = 0.f;                // how fast; and how much from one side: 1 its right, -1 its left
    bool bBlowNose = false;                             // with its nose
    float Door = 0.f;                                   // somebody is on his way in or out: 1 by the door on its right, -1 on its left; 0: nobody is
    const UPoseableMeshComponent* Figure = nullptr;     // of the one at the wheel, who himself is hidden: it also climbs in and out for him

    static FPalmCarStance Of(const APalmVehicle& Car);
};

UCLASS(Config=PalmDriveCam)
class UPalmDriveCamSettings : public UObject
{
    GENERATED_BODY()
public:
    UPROPERTY(Config) int32 DriveCamDefault = 0;
    UPROPERTY(Config) int32 Views = 1;
    UPROPERTY(Config) int32 Lens = 0;
    UPROPERTY(Config) int32 Steady = 0;

    // The boom on springs (palm.DriveCam.Ride) and how much of its swaying is let through (palm.DriveCam.Feel).
    UPROPERTY(Config) int32 Ride = 0;
    UPROPERTY(Config) float Feel = 1.f;

    UPROPERTY(Config) float BlendIn = 0.7f;
    UPROPERTY(Config) float BlendBack = 0.45f;
    UPROPERTY(Config) float BlendDegPerSecond = 110.f;

    UPROPERTY(Config) float FrameClamp = 0.2f;

    UPROPERTY(Config) float ProbeRadius = 10.f;

    UPROPERTY(Config) float LookYawScale = 1.45f;
    UPROPERTY(Config) float LookPitchScale = 1.f;

    UPROPERTY(Config) float RecenterDelay = 1.3f;
    UPROPERTY(Config) float RecenterTime = 0.55f;

    UPROPERTY(Config) float LookBackRoom = 1.5f;

    UPROPERTY(Config) int32 WallLift = 1;

    UPROPERTY(Config) float WallTailRoom = 1.5f;

    UPROPERTY(Config) int32 BodyGuard = 1;

    UPROPERTY(Config) int32 PassThin = 1;

    UPROPERTY(Config) float KeepInFrame = 0.86f;

    UPROPERTY(Config) float BoomScale = 1.f;
    UPROPERTY(Config) float HeightAdd = 0.f;
    UPROPERTY(Config) float FovAdd = 0.f;
    UPROPERTY(Config) float ShakeScale = 1.f;
    UPROPERTY(Config) float LeanScale = 1.f;
    UPROPERTY(Config) float YawLagScale = 1.f;
    UPROPERTY(Config) float VelocityFollowScale = 1.f;

    UPROPERTY(Config) float HoodFov = 70.f;
    UPROPERTY(Config) float HoodFovFast = 84.f;
    UPROPERTY(Config) float HoodFastKmh = 175.f;

    UPROPERTY(Config) float HoodFollow = 22.f;

    UPROPERTY(Config) float HoodRecenterDelay = 1.1f;
    UPROPERTY(Config) float HoodRecenterTime = 0.4f;

    UPROPERTY(Config) float HoodTwoWheelHorizon = 0.5f;

    UPROPERTY(Config) float HoodNoseClear = 22.f;

    UPROPERTY(Config) float HoodEyeOverPelvis = 62.f;

    UPROPERTY(Config) float HoodAheadSedan = 30.f;
    UPROPERTY(Config) float HoodAheadHatchback = 15.f;
    UPROPERTY(Config) float HoodAheadMuscle = 65.f;
    UPROPERTY(Config) float HoodAheadPickup = 85.f;
    UPROPERTY(Config) float HoodAheadSUV = 85.f;
    UPROPERTY(Config) float HoodUpSedan = 0.f;
    UPROPERTY(Config) float HoodUpHatchback = 0.f;
    UPROPERTY(Config) float HoodUpMuscle = 0.f;
    UPROPERTY(Config) float HoodUpPickup = 0.f;
    UPROPERTY(Config) float HoodUpSUV = 0.f;

    UPROPERTY(Config) int32 HoodGuard = 1;

    UPROPERTY(Config) int32 HoodClean = 1;
    UPROPERTY(Config) float HoodCleanKeep = 10.f;
    UPROPERTY(Config) float HoodCleanBack = 0.35f;

    UPROPERTY(Config) FString CabinBodies;
    UPROPERTY(Config) float CabinEyeAhead = 8.f;
    UPROPERTY(Config) float CabinEyeUp = 6.f;

    UPROPERTY(Config) float CabinFov = 55.f;
    UPROPERTY(Config) float CabinFovFast = 60.f;

    UPROPERTY(Config) float CabinYaw = 120.f;
    UPROPERTY(Config) float CabinDown = 35.f;
    UPROPERTY(Config) float CabinUp = 30.f;

    UPROPERTY(Config) float CabinNear = 5.f;
};

UCLASS()
class GULFPROTOTYPE_API UPalmDriveCamLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()
public:
    UFUNCTION(BlueprintPure, Category="Palm Heat|Vehicles")
    static FString GetDriveCamState();
};
