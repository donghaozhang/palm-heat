#pragma once

#include "CoreMinimal.h"
#include "PalmDentShape.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmDent.generated.h"

class APalmVehicle;
class UMaterialInstanceDynamic;
struct FPalmCarMetal;

/** One of the four dents that the materials know: a dish of that radius, pushed by that much, and how badly the paint is scratched in it. In the space of the model. */
struct FPalmDish { FVector Centre = FVector::ZeroVector, Push = FVector::ZeroVector; float Radius = 1.f, Level = 0.f; };

/**
 * What has happened to the sheet metal of each car, blow by blow: where, how wide, how deep. Every dent stays where it is, however many come after it; two at the same place become one deeper one.
 * The cars near the camera have the metal itself bent (PalmDentShape), off the game thread, a frame or two after the blow; further off the materials push it as before.
 *   palm.Dents 1     as said. 0: four round dishes that the material knows, one for each side of the car, as before
 */
UCLASS()
class GULFPROTOTYPE_API UPalmDents : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    struct FBlow
    {
        FVector At = FVector::ZeroVector, In = FVector::ForwardVector;      // in the world: where, and which way the metal goes
        float Closing = 0.f, Along = 0.f;           // cm/s
        float Dose = 0.f, Glass = 0.f;              // as the car counts them, 0 to 1
        const AActor* Thing = nullptr;              // what it was
        uint8 Side = 0;                             // front, rear, left, right
        bool bShot = false, bBlast = false, bScrape = false;
    };
    enum ELamp : uint8 { FrontLeft = 1, FrontRight = 2, RearLeft = 4, RearRight = 8 };

    /** nullptr when palm.Dents is 0. */
    static UPalmDents* In(const UObject* WorldContext);
    void Take(APalmVehicle& Car, const FBlow& Blow);
    /** Its sheet metal itself is bent, or will be in a moment: the materials must not push it as well. */
    static bool Shaped(const APalmVehicle& Car);
    /** Bits of ELamp: the lamps that are broken. */
    static uint8 Dark(const APalmVehicle& Car);
    /** As it was built. */
    static void Mend(APalmVehicle& Car);
    /** Where a place on the car is by now, in the space of its model. */
    static FVector Now(const APalmVehicle& Car, const FVector& Place);
    /** How far the last blow on that side has pushed its metal in, cm. Below 0: nothing known of it. */
    static float Sunk(const APalmVehicle& Car, uint8 Side);
    /** The dents that matter most to a piece (0 the body, 1 and 2 the doors, 3 what else hangs on it), for its material. false: nothing known of any. */
    static bool Dishes(const APalmVehicle& Car, int32 Piece, FPalmDish (&Out)[4]);
    /** Small things on a piece have no bent mesh: their material goes on pushing them. */
    static void Trim(const APalmVehicle& Car, int32 Piece, UMaterialInstanceDynamic* Skin);

    virtual void Tick(float DeltaTime) override;
    virtual void Deinitialize() override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmDents, STATGROUP_Tickables); }
    virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }

private:
    struct FSource;
    struct FBuilt;
    struct FOne;
    FOne* Of(const APalmVehicle& Car) const;
    TSharedPtr<FSource> SourceOf(const FPalmCarMetal& Metal, int32 Piece);
    bool Bends(const FPalmCarMetal& Metal);
    void Make(FOne& One, APalmVehicle& Car);
    bool Wear(FOne& One, APalmVehicle& Car);
    void Undress(FOne& One, bool bForGood);
    void Rest(FOne& One, const FPalmCarMetal& Metal);

    TArray<TSharedPtr<FSource>> Sources;
    TArray<TSharedPtr<FOne>> Cars;
    double NextLook = 0.;
};
