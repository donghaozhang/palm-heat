#pragma once

// How often somebody in the street is given a new pose. Each time he gets one the graphics chip works out his skin and his clothes anew, once for every material he
// wears, and with a hundred people that was the dearest thing in the picture.
//   in the picture     every frame within fifteen metres, 30 times a second up to thirty, then 20, 15, 8 and 4. A long lens brings everybody nearer.
//   out of it          five times a second, for the mirrors and the shadows, and more often close by; his skin only if one of these shows him. Back at once when he comes into the picture or is about to.
//   behind a wall      ten times a second, but only who is too far for the traced reflections: the engine takes all the others for seen
//   busy               who runs, chases, talks or is hurt goes before; a limp body is left alone altogether.
// Those who are due share the frames evenly. What he wears follows the hidden body under it and does not ask for itself every frame any more.
//   palm.Pose 0            as it was: by the distance to the player only
//   palm.Pose.Near 15      metres within which nobody misses a frame; the other distances go with it
//   palm.Pose.Away 5       poses a second for those who are not in the picture
//   palm.Pose.Coarse 12    metres from which on they wear a model one step coarser; 0: never
//   palm.Pose.Report       a line in the log, PALM_POSE; there is one every twenty seconds anyway
// Game thread only.
#include "CoreMinimal.h"

class APalmPed;
class USkeletalMeshComponent;

namespace PalmPoseRate
{
    /** From APalmPed::Decide, a few times a second. Worn: what is seen of him. Dist: to the player, in centimetres.
     *  bStirs: he moves his arms though he stands. bBusy: he does something one would look at. */
    void Note(APalmPed& Ped, USkeletalMeshComponent* Worn, float Dist, bool bSits, bool bStirs, bool bBusy);
}
