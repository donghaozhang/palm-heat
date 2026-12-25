#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineBaseTypes.h"

class APalmVehicle;
class UWorld;

struct FPalmPoliceNear
{

    static int32 Value();
    static bool On() { return Value() != 0; }

    static void FleetSpawned(UWorld* World);

    static void Follow(APalmVehicle& V);

    static float Pursuit(APalmVehicle& V, const FVector& Next, float Turn, float Old, float Dt);

    static void Lights(APalmVehicle& V);

    static bool Swat(const APalmVehicle& V);
    /** How fast a car goes and where to, and how it turns, radians a second. */
    static FVector Moves(const APalmVehicle& V, double& Turns);
    /** Whether the two in this car could notice him: while everybody searches for him only what is before them. */
    static bool Looks(const APalmVehicle& V, const class AGulfCharacter& Hero, const FVector& Target);
    static void SwatNext(APalmVehicle& V, FVector& Next);
    static float SwatPace(APalmVehicle& V, const FVector& Next, float Turn, float Want);

    static void SwatTrailStep(const class APawn* Pawn);

    static bool ClipOn(const UObject* WorldContext);
    static void ClipFleet(UWorld* World, TFunctionRef<APalmVehicle*(const TCHAR* Id, float X, float Y, float Base, float Heading)> Make);
    static bool ClipNext(APalmVehicle& V, FVector& Next);
    /** Bend: how its way curves, 1/cm, to the right. Whoever stands beside that way does not stop it, although its nose may point at him. */
    static float ClipPathClear(APalmVehicle& V, float Want, bool bCars, float Bend = 0.f);
    /** The way the lane goes that is nearest to this place, if it goes about as Heading does. False: no lane. */
    static bool LaneAlong(const FVector& Here, const FVector& Heading, FVector& Way);
    /** So much of that lane still lies before this place, in centimetres, or less than nothing if there is none. Aside: so far to the right of its middle. */
    static double LaneLeft(const FVector& Here, const FVector& Way, double* Aside = nullptr);
    /** So far a car of this half width can be shifted to the left and right of this place before its side is over the kerb. False: no lane goes that way there, or palm.Police.Park is 0. */
    static bool KerbRoom(const FVector& Here, const FVector& Way, double Half, double& Left, double& Right);

    // Round a car that does not move (PalmPoliceRound.cpp); palm.Police.Round 0: it waits behind it.
    static void Wish(const APalmVehicle& V, float Pace);                        // each frame: how fast it would go if nothing stood there
    static float Wished(const APalmVehicle& V);
    static void HeldBy(const APalmVehicle& V, const APalmVehicle* By);          // and what does
    static bool Round(APalmVehicle& V, float& Want);                            // last of all. True: it steers and paces the car now
    static bool MayBack();
    static bool GoesRound(const APalmVehicle& V);                               // it is at it: nobody else steers meanwhile
    static void RoundOver(const APalmVehicle& V);                               // it has been put elsewhere, or its call is over: that way round is no more
    static void HoldTraffic(UWorld& World, float Seconds);                      // for a look at it: the cars of the traffic near him stand still
    static bool Rows();                                                         // it does not wait behind those who stand at a light
    /** Slow, and before a light that is not green for it: it will stand there for a while. */
    static bool AtRed(const APalmVehicle& W);
    /** Who stands right before W in the same row, as at a light. Null: nobody. */
    static const APalmVehicle* BeforeIt(const APalmVehicle& W, const APalmVehicle& Not);
    /** It goes past people who wait at a light and over the crossing after them: slowly there, for so long, and not back into the row beside it. */
    static void TakeCare(const APalmVehicle& V, double Seconds);

    // Several cars that chase him together while he drives (PalmPoliceChase.cpp). palm.Police.Chase 0: only the truck and one patrol car, in a row.
    static void ChaseStep(UWorld& World);                                       // each frame, whether he lives or not
    static void ChaseFleet(UWorld& World);                                      // the cars for it, while the city is made
    static bool ChaseHas(const APalmVehicle& V);                                // it is driven as part of a chase now, and in no other way
    static bool ChaseSpare(const APalmVehicle& V);                              // one of those that are only there for a chase: nobody else sends for it
    static float ChaseDrive(APalmVehicle& V);                                   // steers it. The pace it wants, backwards less than nothing
    static bool ChaseBrings(const class APawn& Pawn);                           // he drives, or two of them are with him: then the patrol cars come by that way and not by TryPut
    static bool ChaseHoldsTruck(const class APawn& Pawn, int32 Level);          // and the truck is not sent for yet
    static bool ChaseShows(const APalmVehicle& V, bool bSiren);                 // near enough to throw light on the street, or to be heard among the others
    static void ChaseOut(TArray<APalmVehicle*>& Out);                           // those of its own that are on the street

    /** A police car with its bar lit comes up behind this man, or would where he wants to go: Aside is beside its way. False: none does. */
    static bool ComesUpon(const class ACharacter& Man, const FVector& Goal, FVector& Aside);

    static void AfterCall(UWorld& World, const class APlayerController& PC, const class APawn& Pawn, int32 Level, double Now);
    static void Leave(APalmVehicle& V);
    static bool Wreck(const APalmVehicle& W);
    static bool CarAlone();
    static void Officers(UWorld& World, const class APlayerController& PC, const class APawn& Pawn, int32 Level, double Now);

    struct FView;
    struct FBar;
    struct FChase;

private:
    friend struct FPalmPoliceCrew;
    static bool LawOn();
    static APalmVehicle* Unit(bool bTruck);                                     // the patrol car or the truck that has been sent for him
    static bool Knows(const class APawn& Him, FVector& Where);                  // where he is, or false and where he was seen last
    static bool SeenAt(UWorld& World, const class APlayerController& PC, const APalmVehicle& V, const FVector& Centre, float Yaw);
    static void DriveOff(APalmVehicle& V);                                      // its call is over: round the block as one of the traffic
    static void WorldTick(UWorld* World, ELevelTick Type, float DeltaSeconds);
    static bool TryPut(UWorld& World, class APlayerController& PC, class APawn& Pawn, int32 Level, bool bSwat = false);
    static bool Seen(UWorld& World, const FView& View, const APalmVehicle& V, const FVector& Centre, float Yaw, const struct FCollisionQueryParams& Query, int32* OutInPicture = nullptr);
    static void MakeBar(APalmVehicle& V, FBar& Bar);
    static float Careful(APalmVehicle& V, float Want);
    static void Sirens();
};
