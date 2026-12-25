#pragma once

#include "CoreMinimal.h"

struct FPalmTiny;
class UMaterialInterface;
class UStaticMesh;

/** A mesh of something thin that is seen from both sides: paper, a leaf, a wing. FPalmTiny::Make turns its far side away from the sky and from every lamp, and the paint has no
    light that comes through, so that side is black. Here the normals of both sides lean to the shape's own +Z: by Sky 0 not at all, by 1 altogether. Bodies take about .6: their
    bellies are no longer black, but one still sees that they are round. Creased turns them this way and that from corner to corner, as if it had been crumpled. */
GULFPROTOTYPE_API UStaticMesh* PalmThin(UObject* Outer, const FPalmTiny& Of, TConstArrayView<UMaterialInterface*> Slots, float Sky, float Creased = 0.f);
