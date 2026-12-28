#pragma once

#include "CoreMinimal.h"
#include "PalmModel.h"

class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UStaticMesh;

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
/** In the measure of the world, from Origin on. Paints: one section for each, in this order. Far: the same cloth for a distance, a fifth of the triangles between points that
    are picked from the first, and nowhere much more than a centimetre beside it. */
FPalmCast Sew(const FCanopy& Of, const FVector& Origin, uint32 Seed, TConstArrayView<UMaterialInterface*> Paints, FPalmCast* Far = nullptr);
constexpr double FarOff = 1.2;         // so many centimetres is the second at the most beside the first, along the hem
/** One mesh of both, for anything that is to be plainer from afar. The second is drawn from where Off, how many centimetres it is beside the first at the most, is less than a point
    of a picture 1080 lines high, through any lens of up to 90 degrees; the near end of a long thing counts.
    Whoever asks for it keeps it in a UPROPERTY; null when there is nothing in it. */
UStaticMesh* Mesh(UObject* Outer, const FPalmCast& Near, const FPalmCast& Far, TConstArrayView<UMaterialInterface*> Paints, double Off = FarOff);
}
