#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmLawn.generated.h"

class ALandscapeProxy;
struct FMinimalViewInfo;

// A lawn right in front of the camera is the dearest thing in this city. Every blade is cut out of a card, and what grows between three and twelve metres away
// kept the graphics chip busy for half a frame: 44 to 52 frames a second on the grass by the sea, and 60 on the pavement beside it (M4 Pro, 1920x1080,
// balanced). The engine's own time of the chip does not show it, and fewer pixels help little: it is the number of triangles.
//
// The renderer draws things so finely that a side of a triangle is about one point of the picture. While grass fills the view near the camera it may be up to
// three points, by how much of the view the grass takes up, and back again with the last of it. The lawn looks the same but for a few blades. So do houses,
// neon and cars, even two metres away: in this quality half the width of the picture is drawn, and it is put together from several frames.
//
// A film camera far away with a long lens has it worse: the grass thirty metres off is as near to it as that before one's feet, and lies flatter. A strip of it
// behind him took 13 of 24 milliseconds. So the longer the lens, the farther away it looks; from 40 degrees on any strip in the picture will do.
//
// By night it stops at two points. At three the strings of small lamps round the palms would lose their light, and the ribbons that take over from them far
// away (UPalmFarLights) must not come nearer for the sake of a lawn: they go by Plain.
//
//   palm.Lawn 0          as before, at once
//   palm.Lawn.Most 3     points at most, by day
//   palm.Lawn.Lens 0     through any lens only what grows near the camera counts, as before
//   palm.Lawn.Status     says what it sees
// Only in the balanced quality, which is to have 60 frames a second. Films, stills and the other two qualities are left as they are.
UCLASS()
class GULFPROTOTYPE_API UPalmLawn : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmLawn, STATGROUP_Tickables); }
    FString Status() const;

    /** The renderer has its own value again until the next look. For whoever is about to change that value himself and keep what was there. */
    static void GiveBack();
    /** How many points a side of a triangle may have without the lawn: what the quality says. */
    static float Plain();

private:
    /** How much of the ground near the camera and in the picture is lawn, 0 to 1. What near means goes by the lens. */
    float Look(const FMinimalViewInfo& View);

    TArray<TWeakObjectPtr<ALandscapeProxy>> Lands;
    float NextLands = 0.f, NextLook = 0.f;      // seconds
    float Share = 0.f;
    FVector LastEye = FVector::ZeroVector, LastAhead = FVector::ForwardVector;
    float LastFov = 0.f;                        // of the frame before
    float Nearer = 1.f;                         // so many times as large as through the usual lens
    int32 Groups = 0;                           // of tufts that were looked at
    float Took = 0.f, TookMost = 0.f;           // microseconds
};
