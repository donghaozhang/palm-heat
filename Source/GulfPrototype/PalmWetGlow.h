#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmWetGlow.generated.h"

class APalmVehicle;
class ULocalLightComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class USceneComponent;
class UStaticMesh;
class UStaticMeshComponent;

// The long streaks of light a wet road draws under every lamp. The traced reflections leave most of them out: the cards that make a car's lamps burn
// are not in the traced scene, and the street's lamps are tiny. So a soft streak lies on the ground where a mirror would show the lamp, stretched
// towards the camera. Forty of them, made at the start: up to sixteen for the nearest cars, twenty-four for the nearest lamps and signs of the street.
// With a material of its own a streak is a sheet from the lamp's foot towards the eye, and every point of the picture asks the small slopes of the ground there
// whether they throw the lamp at the eye: it breaks into dashes that belong to the road. Without that material it has the shape its corners give it.
UCLASS()
class GULFPROTOTYPE_API UPalmWetGlow : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

    void Prepare(UWorld& World);
    void Step(UWorld& World, float Wet, float Dark, float DeltaTime);
    void Hide();
    void Spare(bool bOn) { bSpare = bOn; }              // the frames come late: half of the streaks
    FString Status() const;

    // Letters of light over a street, which draw their colour on it when it is wet. Whoever puts up a sign tells of it once; it is forgotten when Part, which carries it, goes.
    // Face: out of the picture side, or zero if it is read from both. Half: from Middle to its end along Along, in centimetres.
    static void Sign(const USceneComponent* Part, const FVector& Middle, const FVector& Face, const FVector& Along, double Half, const FLinearColor& Colour);

private:
    struct FStreak
    {
        TWeakObjectPtr<APalmVehicle> Car;               // either a car's lamp
        int32 Which = 0;
        TWeakObjectPtr<ULocalLightComponent> Lamp;      // or one of the street
        uint32 Sign = 0;                                // or a piece of a sign
        FVector At = FVector::ZeroVector;
        float GroundZ = 0.f, FloorZ = 0.f;              // under the lamp, and where the streak lies
        FLinearColor Tint = FLinearColor::Black;
        float Strength = 0.f, Share = 0.f, GlowShown = -1.f, HighShown = 0.f, SlopeShown = 0.f;
        float Wide = 1.f;                               // letters are larger than a lamp, and so is what the road makes of them
        int32 Blocked = 0;                              // so many looks in a row found something between a car's lamp and its image; two: it is gone
        bool bUsed = false, bWanted = false, bVisible = false;
        FVector PlaceShown = FVector::ZeroVector;
        FVector2D SizeShown = FVector2D::ZeroVector;
        double YawShown = 0.;
    };
    static constexpr int32 ForCars = 16, ForLamps = 24;

    UStaticMesh* Streak(UMaterialInterface* Material, double Lamp, uint32 Seed);
    void Dress(bool bNow, bool bAsk);
    bool WantsReal() const;
    void Lay(int32 I, FStreak& S, const FVector& Camera, double Away, double Yaw, float Wet);       // the sheet of the better kind
    bool Behind(const FVector& Foot, double Yaw, const FVector2D& Size) const;                      // whether nothing of such a sheet can be in the picture
    void TakeCars(UWorld& World, int32 Eye);
    void TakeLamps(UWorld& World, int32 Eye);
    void TakeSigns(const UWorld& World, const FVector& Camera, const FVector& Ahead);
    void CheckOne(UWorld& World, const AActor* His);
    void Look(int32 Eye);
    int32 EyeOf(int32 I) const { return EyesNow > 1 ? I & 1 : 0; }
    void CheckCar(UWorld& World, const FVector& Camera, FStreak& S);
    static FVector Mirror(const FStreak& S, const FVector& Camera, double& Away);

    UPROPERTY(Transient) TObjectPtr<AActor> Holder;
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Cards;
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> Shapes;        // the oval, two streaks of cars, two of posts
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Glows;
    UPROPERTY(Transient) TObjectPtr<UStaticMesh> Sheet;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Waters;       // of the better kind; none if the game has no such material
    TArray<FStreak> Streaks;
    struct FNear { double Away = 0.; TWeakObjectPtr<ULocalLightComponent> Lamp; uint32 Sign = 0; };
    TArray<FNear> Found;            // of the round through the street's lamps that goes on
    TSet<TWeakObjectPtr<ULocalLightComponent>> Useless;     // no street under them: lit rooms, the tops of towers
    int32 LampAt = 0, CheckAt = 0, CarAt = 0;
    float Time = 0.f;
    // A streak lies on the way to one eye. While a film camera has half of the window every second streak is for that one.
    FVector EyeAt[2] = {FVector::ZeroVector, FVector::ZeroVector}, EyeAhead[2] = {FVector::ForwardVector, FVector::ForwardVector};
    double EyeHalf[2] = {.4363, .4363};
    int32 EyesNow = 1, LampEye = 0;
    double Zoom = 1., Within = -1.;     // of the eye whose turn it is: how much nearer the lens brings things than one of 50 degrees; how far aside of its middle the picture ends, as a cosine
    uint32 Ticks = 0;
    int64 Laid = 0, Left = 0;           // sheets, since palm.Weather.WetGlow.Rest was last turned
    bool bRests = true;
    bool bPrepared = false, bShown = false, bSaid = false, bSaidSigns = false, bSpare = false, bLong = false, bReal = false;
};
