#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmCarCloseUp.generated.h"

class APalmVehicle;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class UPoseableMeshComponent;
class USpotLightComponent;
class UStaticMeshComponent;
class UTexture;
struct FPalmCarInside;
struct FPalmCarLook;

/** One slot of a car and its two materials: the one it came with, into which the lamps of the evening, the police and the dents write, and the one for close by. */
USTRUCT()
struct FPalmWornSlot
{
    GENERATED_BODY()
    UPROPERTY() TObjectPtr<UMaterialInterface> Was;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Now;
    TWeakObjectPtr<UStaticMeshComponent> Piece;
    int32 Slot = 0;
    bool bCover = false;            // the glass before a lamp, which itself is another slot
    uint8 What = 0;                 // 1 lamp, 2 glass, 4 instruments: the switches, as bits; 8 is what clear glass shows of the cabin
    float Stays = 0.f;              // a window that is dark on purpose, and does not clear when one comes near
    float Lights = 0.f;             // as both of them have it
    FLinearColor Dents[8];
};

USTRUCT()
struct FPalmCloseCar
{
    GENERATED_BODY()
    UPROPERTY() TArray<FPalmWornSlot> Worn;
    TWeakObjectPtr<APalmVehicle> Car;
    TWeakObjectPtr<UPoseableMeshComponent> Rider;       // whoever has the wheel in his hands
    const FPalmCarInside* Inside = nullptr;
    float Far = 1.e9f;              // cm from the camera, through its lens
    uint8 Wears = 0;                // what of it is on the car
    bool bTurns = false;            // its steering wheel does
    bool bCracked = false;          // some of the glass in its body is
    bool bDriven = false;
    float Shows[4] = {}, Aims[4] = {};                  // stop, reverse, left, right: 0 to 1, as it is and as it is going to be
    double HeardAt = -1.;           // when somebody last said so: a car nobody speaks for has them dark
    float Shine = 0.f, Afar = -1.f, Day = 0.f, Wet = -1.f, Night = 0.f;
    int8 Wipes = -1;
    float Smoke = .66f, Dark = .66f;                    // how much light its panes keep out when one looks straight through, and how much the old ones did
    float Steer = 0.f, Speed = 0.f, Revs = 0.f, Hands = 0.f, Turning = 0.f;
    float Roof = 0.f;               // the lamp in its roof, 0 to 1: on with a door, and for a moment after it
};

// What one sees of a car from close by. Its lamps have a bowl with a bulb behind ribbed glass, and cells at the rear that shine from within; the glass shows who sits behind it and the sky at once,
// has drops on it in the rain and wipers; the steering wheel turns with the front wheels and with his hands on it; the needles move; a little light in the cabin shows the seats, and at night the
// instruments shine on him; after dark a lamp in the roof burns while a door is open. The few cars near the camera and his own have all this, and a few metres further off they have their old
// materials again. palm.CarLampBowl, palm.CarGlazing, palm.CarDash, palm.CarCabinLight, palm.CarDoorLight: 0 leaves each of these out.
UCLASS()
class GULFPROTOTYPE_API UPalmCarCloseUp : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void OnWorldBeginPlay(UWorld& InWorld) override;
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmCarCloseUp, STATGROUP_Tickables); }

    /** From UPalmCarSignals, every frame: what the lamps of this car show, 0 to 1. True: they show it themselves. */
    bool Signal(const APalmVehicle& Car, float Stop, float Back, float Left, float Right);
    /** How much of the glows that hang before the lamps of this car is wanted, 0 to 1: none from close by, where the lamps shine from within and a ball of light would hide their cells, all from afar. */
    float Outside(const APalmVehicle& Car, const FVector& Eye) const;
    /** The material the slot came with, when the one for close by is on it now; else Seen. */
    UMaterialInterface* Under(const UStaticMeshComponent* Piece, int32 Slot, UMaterialInterface* Seen) const;
    void Tell() const;

private:
    UPROPERTY(Transient) TArray<FPalmCloseCar> Cars;        // those that wear it first, and those that have worn it lately
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInterface>> Skins;
    UPROPERTY(Transient) TArray<TObjectPtr<UTexture>> Pictures;             // of the lamps, six for each body
    TArray<int8> Learnt;            // for each body: 1 its pictures are there, -1 it has none, 0 nobody has looked
    UPROPERTY(Transient) TObjectPtr<AActor> Holder;
    UPROPERTY(Transient) TArray<TObjectPtr<UPointLightComponent>> Lamps;
    TArray<float, TInlineAllocator<4>> Shines;
    UPROPERTY(Transient) TObjectPtr<AActor> Roofs;          // there from the first door that is opened in the dark
    UPROPERTY(Transient) TArray<TObjectPtr<UPointLightComponent>> Domes;
    UPROPERTY(Transient) TArray<TObjectPtr<USpotLightComponent>> Spills;    // what falls out over the sills
    TSet<FString> Said;
    double LookAt = 0., WearAt = 0., CutAt = -1.e9;
    FVector EyeWas = FVector::ZeroVector;
    float Lens = 1.f;               // how much larger it shows everything than one of ninety degrees
    uint8 Wants = 0;
    bool bAfar = false;             // the material of the lamps knows how bright the ones before them were
    int32 Turn = 0;

    void Choose(const FVector& Eye, float Zoom, const APalmVehicle* His, bool bSpare);
    bool Learn(int32 Row, const UStaticMeshComponent& Body);
    void PutOn(FPalmCloseCar& Each, const FPalmCarLook& Look, uint8 What);
    void TakeOff(FPalmCloseCar& Each, uint8 What);
    void Follow(FPalmCloseCar& Each, bool bAll);
    void Drive(FPalmCloseCar& Each, const FPalmCarLook& Look, float Dt);
    void Light(const FVector& Eye, float Dt);
    void Doors(float Dt);
    bool HangRoofs();
};
