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

/** One blow that a car has taken, for whoever answers it: the camera, the springs, people. */
struct FPalmCrash
{
    TWeakObjectPtr<APalmVehicle> Car;
    TWeakObjectPtr<const AActor> Thing;             // what it was
    FVector At = FVector::ZeroVector, In = FVector::ForwardVector;          // in the world: where, and which way it was pushed
    float Closing = 0.f, Along = 0.f;               // cm/s: this car's share of the pace straight into it, and along it
    float Dose = 0.f;                               // 0 a knock, .3 at forty five kilometres an hour into a wall, 1 the end
    uint8 Side = 0;                                 // front, rear, left, right
    uint64 Frame = 0;
};

/**
 * What has happened to the sheet metal of each car, blow by blow: where, how wide, how deep. Every dent stays where it is, however many come after it; two at the same place become one deeper one.
 * The cars near the camera have the metal itself bent (PalmDentShape), off the game thread, a frame or two after the blow; further off the materials push it as before.
 * A window cracks where the blow or the bullet was, and falls out with the next one. The mesh loses it then, but for some teeth in the frame.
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
    /** true: it sees to the windows as well. */
    bool Take(APalmVehicle& Car, const FBlow& Blow);
    /** Something goes on rubbing along its flank (2 left, 3 right), from X0 to X1 of its length: the scrape that is there grows as far, or there is one from now on. Pace: cm/s. */
    void Rub(APalmVehicle& Car, uint8 Side, float X0, float X1, float Pace);
    /** The blows since you asked last; keep Seen, and start with 0. They are told with palm.Dents 0 as well. */
    static void Since(const UObject* WorldContext, uint32& Seen, TFunctionRef<void(const FPalmCrash&)> Each);
    static void Tell(APalmVehicle& Car, const FBlow& Blow);
    /** The windows of this car crack and fall out one by one, by the mesh. */
    static bool Panes(const APalmVehicle& Car);
    /** What a shot that comes along there strikes is glass. */
    static bool OnGlass(const APalmVehicle& Car, const FVector& At, const FVector& Way);
    /** The window of that door (1 left, 2 right) has fallen out. */
    static bool Fallen(const APalmVehicle& Car, int32 Door);
    /** The cracks in the panes of a piece: Level 1 to 2 a blow, over 2 a bullet. false: as before. */
    static bool Stars(const APalmVehicle& Car, int32 Piece, FPalmDish (&Out)[4]);
    /** Its sheet metal itself is bent, or will be in a moment: the materials must not push it as well. */
    static bool Shaped(const APalmVehicle& Car);
    /** Another number, another shape of its metal; 0: as it was built, but for the holes of bullets. */
    static uint32 ShapeOf(const APalmVehicle& Car);
    /** How its metal is bent, for what lies on it with a mesh of its own. It is a copy, to be used beside the game. nullptr: as it was built. */
    static TSharedPtr<const PalmDentShape::FBend> BendOf(const APalmVehicle& Car);
    /** The part of the metal that something at this place is fixed to. */
    static uint8 PartAt(const PalmDentShape::FFrame& Frame, const FVector3f& At);
    /** Bits of ELamp: the lamps that are broken. */
    static uint8 Dark(const APalmVehicle& Car);
    /** As it was built. */
    static void Mend(APalmVehicle& Car);
    /** The mesh that a piece was built with (0 the body, 1 and 2 the doors), whatever it wears by now: the bent ones keep no triangles in memory for anybody to read. */
    static class UStaticMesh* AsBuilt(const APalmVehicle& Car, int32 Piece);
    /** Where a place on the car is by now, in the space of its model. */
    static FVector Now(const APalmVehicle& Car, const FVector& Place);
    /** How far the last blow on that side has pushed its metal in, cm. Below 0: nothing known of it. */
    static float Sunk(const APalmVehicle& Car, uint8 Side);
    /** How high its metal stands at a place, in the space of its model: what falls onto the car lies there. false: nothing is there, or nobody knows. */
    static bool Top(const APalmVehicle& Car, float X, float Y, float& Height);
    /** The dents that matter most to a piece (0 the body, 1 and 2 the doors, 3 what else hangs on it), for its material. false: nothing known of any. */
    static bool Dishes(const APalmVehicle& Car, int32 Piece, FPalmDish (&Out)[4]);
    /** Something small and stiff has been fixed to its body, with this tag on it, and has to go where the metal is by now. */
    static const FName Stiff;
    static void Settle(const APalmVehicle& Car);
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
    static void Read(const TSharedPtr<FSource>& S, const struct FStaticMeshLODResources& Lod);
    /** Where a shot meets what is seen of the car, and what that is made of. */
    bool Strike(const FOne* One, const FPalmCarMetal& Metal, const FVector& At, const FVector& Way, FVector3f& Place, FVector3f& Face, uint8& Kind, int32& Pane);
    bool Crack(FOne& One, APalmVehicle& Car, const FPalmCarMetal& Metal, const FPalmDent& D, const FBlow& Blow);
    /** Into: which way the blow pushed the car, in the world; what the car lost of its pace by that, the crumbs lose too. */
    void Fall(FOne& One, APalmVehicle& Car, const FPalmCarMetal& Metal, int32 Pane, const FVector& Into = FVector::ZeroVector);
    bool Bends(const FPalmCarMetal& Metal);
    void Make(FOne& One, APalmVehicle& Car);
    bool Wear(FOne& One, APalmVehicle& Car);
    void Undress(FOne& One, bool bForGood);
    void Rest(FOne& One, const FPalmCarMetal& Metal);

    TArray<TSharedPtr<FSource>> Sources;
    TArray<TSharedPtr<FOne>> Cars;
    /** A mesh that no car wears any longer gives back its memory at once: under fire a car gets a new one four times a second, and the engine sweeps once a minute. */
    void Retire(class UStaticMesh* Mesh);
    void LetGo();
    struct FOld;
    TArray<TSharedPtr<FOld>> Olds;
    double NextLook = 0.;
    TArray<FPalmCrash> Told;            // the last ones, in a ring
    uint32 Tolds = 0;
};
