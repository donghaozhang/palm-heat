#pragma once

#include "CoreMinimal.h"
#include "PalmShots.h"

class APalmVehicle;
class UWorld;

// The cutting room. PalmShots knows how to film somebody and whether there is room for it; this knows which picture belongs after the last one. It cuts in
// scenes: the place first, then him, then his face or a part of the car, and the place again. Three of the same size one after the other, a jump of a few degrees
// and a side from which he would all at once go the other way cost so much that they come only where there is no room for anything else. The more goes on, the
// shorter they are, and while they are after him the nearest of them is to be seen, too. Two who talk are filmed over each other's shoulders, always from the
// same side of them. palm.Shots.Edit 0: every picture is chosen by itself, as it was before.
namespace PalmCut
{
bool IsOn();
/** palm.Shots.Door: the film knows when the player himself gets into a car or out of it. */
bool AtDoors();
/** Before the door he gets in or out by, on the ground: the one he uses, or would from where he is. OutFlank: 1 on the right of the car, -1 on its left. */
FVector DoorFor(const APalmVehicle& Car, const PalmShots::FSubject& Him, double* OutFlank = nullptr);
/** palm.Shots.Stuck: he has stood in his car for so long that what shows it from behind has nothing left to show. */
bool Stuck(const PalmShots::FSubject& Him, double StillFor);

enum class EScene : uint8 { Walks, Stands, Drives, Chased, Boards, Talks, Count };
const TCHAR* Name(EScene Scene);
EScene SceneOf(const PalmShots::FSubject& Him, double StillFor);

/** 0 his face or a part of the car, 1 from the waist up, 2 from the knees up, 3 all of him, 4 the place with him in it, 5 a whole street. */
int32 SizeOf(const PalmShots::FSubject& Him, const FVector& Eye, const FVector& Heart, double Fov);
int32 SizeOf(const PalmShots::FShot& Shot, const PalmShots::FSubject& Him);
/** How he goes through a picture from there, as in FBefore::Flow. */
double FlowOf(const PalmShots::FSubject& Him, const FVector& Eye, const FVector& Heart);
/** The same for one that would begin now. */
double FlowOf(const PalmShots::FShot& Shot, const PalmShots::FSubject& Him);
/** 0 a quiet walk, 1 all of them are after him. */
float Tension(const UWorld& World, const PalmShots::FSubject& Him, int32 Stars);
/** So many seconds for a picture of that size. */
float Length(int32 Size, float Tense);
/** After dark: how much burns in a picture with him there, 0 nothing, 1 enough of it; and 1 by day. */
float Lights(const PalmShots::FShot& Shot, const PalmShots::FSubject& Him, const FVector& Then, double Yaw, double* OutDown = nullptr);

/** As PalmShots::Offer, by the rules above; the likeliest first. */
void Offer(PalmShots::FPlan& Plan, const PalmShots::FSubject& Him, const PalmShots::FBefore& Before, PalmCut::EScene Scene, const TCHAR* Why, double Lead, PalmShots::EKind Only);
/** The one there is always room for: some way behind him, as he goes. It comes nearer where there is a wall. */
PalmShots::FShot Trail(const PalmShots::FSubject& Him);

/** What the film was like, for the log: the numbers by which one cut of it can be compared with another. */
struct FTally
{
    int32 Shots = 0, Crossed = 0, Alike = 0, Jumps = 0, Reasons = 0;    // he went the other way all at once; three of one size; nearly the same place; cut for something that happened
    double Film = 0., Own = 0., Hidden = 0., Crowded = 0.;              // seconds: of film, of his own view between, with something before him, with something right before the lens
    double Black = 0.;                                                  // of film after dark in which hardly a lamp burns

    void Cut(bool bCrossed, bool bAlike, bool bJump, const TCHAR* Why);
    /** Once in a while, and when it is over. */
    void Say(const TCHAR* When);
};
}
