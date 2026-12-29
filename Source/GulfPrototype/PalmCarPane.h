#pragma once

#include "CoreMinimal.h"
#include "PalmDent.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmCarPane.generated.h"

class APalmVehicle;
class UStaticMesh;
struct FPalmCarMetal;

/**
 * The panes of the low car that is not one of the pack (Calima). Every bullet leaves a web of its own where it went in: a dark hole in a ring of crushed glass, long cracks that fork and stop at older
 * ones, and broken arcs between them, fewer towards the outside. The webs are thin strips that lie on the pane and swing with its door; the pane under them stays the glass that it was, with its mirror.
 * Nothing in them shines by itself. Far away the same strips are wider and paler, by the size on the screen, and at last fade out.
 * A door window falls out with the shot that is too much for those of the pack as well (UPalmDents::Take); the others only fill with cracks, up to that number.
 *   palm.CarPane 1     as said. 0: the broad rays of the material, as before
 */
UCLASS()
class GULFPROTOTYPE_API UPalmCarPane : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    /** Nothing for a car without such panes. */
    static void Take(APalmVehicle& Car, const FPalmCarMetal& Metal, const UPalmDents::FBlow& Blow);
    /** What comes along there meets a pane before it meets metal. */
    static bool OnGlass(const APalmVehicle& Car, const FPalmCarMetal& Metal, const FVector& At, const FVector& Way);
    /** The window of that door (1 left, 2 right) has fallen out. */
    static bool Fallen(const APalmVehicle& Car, int32 Door);
    static void Mend(const APalmVehicle& Car);

    virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void Tick(float DeltaTime) override;
    virtual void Deinitialize() override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmCarPane, STATGROUP_Tickables); }

    struct FSource;
    struct FOne;
    struct FWait { TWeakObjectPtr<APalmVehicle> Car; FVector At = FVector::ZeroVector, Way = FVector::ForwardVector; float Glass = 0.f; uint8 Side = 0; bool bShot = false; };       // in the space of the model
    struct FPlace { FVector3f At = FVector3f::ZeroVector, Out = FVector3f::UpVector; int32 Piece = -1, Pane = -1; };
    /** For the console: a real shot at the nearest car, through the damage that a weapon does. Side 0 front, 1 rear, 2 left, 3 right. */
    void Try(int32 Side, float Along, float Up, bool bOther);
    void Tell() const;

private:
    bool Strike(const FOne* One, const FPalmCarMetal& Metal, const FVector& At, const FVector& Way, FPlace& Out) const;
    void Answer(APalmVehicle& Car, const FPalmCarMetal& Metal, const FWait& Blow);
    void Add(FOne& One, APalmVehicle& Car, const FPalmCarMetal& Metal, const FPlace& Place, float Reach, bool bShot);
    void Fall(FOne& One, APalmVehicle& Car, const FPalmCarMetal& Metal, int32 Piece);
    void Keep(FOne& One) const;
    void Show(FOne& One, const FVector& Eye, float Dots) const;
    void Read();

    TSharedPtr<FSource> Source;
    TArray<TSharedPtr<FOne>> Cars;
    TArray<FWait> Waiting;
};
