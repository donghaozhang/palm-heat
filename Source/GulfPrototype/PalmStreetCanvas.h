#pragma once

#include "CoreMinimal.h"
#include "PalmModel.h"

class UInstancedStaticMeshComponent;
class UMaterialInterface;

// The striped canopies of the promenade are rows of flat boards, a colour and white by turns. Over such boards goes canvas: it sags between the rafters, is drawn askew at
// their ends, is wrapped round the front bar and hangs down in tongues, one width of cloth to a stripe (Resources/PalmDetail/Street/Canopy_*). The boards stay as its lining.
namespace PalmStreetCanvas
{
constexpr int32 Widths = 6;                     // on the picture, side by side

struct FBoard
{
    FVector Middle, Down, Up;                   // Down: along the slope; Up: away from its upper face
    double Long = 0., Wide = 0., Thick = 0.;
    UMaterialInterface* Paint = nullptr;
};
/** From left to right for whoever stands before it. */
struct FCanopy { TArray<FBoard> Boards; };

void Gather(const UInstancedStaticMeshComponent& Part, const FBox& Within, TArray<FBoard>& Into);
void Sort(TArray<FBoard>&& All, TArray<FCanopy>& Into);
/** In the measure of the world, from Origin on. Paints: one section for each, in this order. */
FPalmCast Sew(const FCanopy& Of, const FVector& Origin, uint32 Seed, TConstArrayView<UMaterialInterface*> Paints);
}
