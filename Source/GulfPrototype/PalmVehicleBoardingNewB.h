#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineBaseTypes.h"

class AActor;
class APalmVehicle;
class ACharacter;
class UPoseableMeshComponent;
class USkinnedMeshComponent;
class UStaticMeshComponent;
class UWorld;

struct FPalmBoardNewB
{

    static int32 Mode();

    // palm.Board.Kerb
    static bool StepsOverKerb();

    // palm.Board.Touch: getting out he takes the other door when there is no room for him at this one
    static bool TriesBothDoors();

    static bool OwnsDoor(const APalmVehicle& Car, const ACharacter* Character);

    static bool Pose(APalmVehicle& Car, float IntoSeat);

    static bool Takes(const APalmVehicle& Car, const ACharacter* Who, float Side) { return Eligible(Car, Who, Side); }

    // Out at the door the way he got in, last key first. It moves the place where he ends, and Pose does the rest; false leaves all as it was.
    static bool BeginOut(APalmVehicle& Car);

    // The old way out, when there was no room for this one at either door or the car stands crooked: his knees bend until his head is under the edge of the roof.
    static void Stoop(APalmVehicle& Car);

    // palm.Board.Handover: as he gets out he takes, out of sight, the stance in which he stands there afterwards, and the figure ends in that one, not in what he was doing when he got in.
    static void Stands(APalmVehicle& Car);
    // In place of the figure he himself, in the pose it had last, and from there over into his own. Then the line PALM_BOARD_SEAM: how far his hip, his head and his shoes went from the last picture to this one.
    static void HandOver(APalmVehicle& Car, ACharacter& Who);
    // Where they are in the picture that is on the screen now, and the same line for the way in.
    static void Drawn(const APalmVehicle& Car, const USkinnedMeshComponent& Body);
    static void TookOver(const APalmVehicle& Car);

    // At the end of it: the leaf fell shut before, and was heard.
    static bool ShutOut(const APalmVehicle& Car);

    // Of getting in at the right door: it fell shut, and was heard, before he moved across to the wheel.
    static bool ShutIn(const APalmVehicle& Car);

    // At the right door the leaf is heard when it moves, for there he is also under way in the seats.
    static bool HearsDoor(const APalmVehicle& Car);

    // Cut short by his death or because the game took him away. True: from here on the leaf falls shut by itself. The dead man's place is by the car where he was last seen, if there is room.
    static bool BreaksOff(APalmVehicle& Car, bool bDead, FTransform& OutPlace, bool& bOutPlaced);

    // He is dead and goes limp where he is. The bones of the figure in the world, and where he himself has to be for that: over the ground, below or beside his hip.
    static bool Holds(const APalmVehicle& Car, TMap<FName, FTransform>& OutBones, FTransform& OutPlace);
    // Those bones for his own body, before it goes limp.
    static void Lends(ACharacter& Who, const TMap<FName, FTransform>& Bones);
    // The door stays as it is and Shell bears him until he is let out of the clinic. Then the door falls shut. Was is where the hip of the figure was.
    static void Waits(APalmVehicle& Car, ACharacter& Who, AActor* Shell, const FVector& Was);

    // Somebody else at a front door, over the plain blend from standing at Door (0) to sitting at Seat (1): one shoe after the other from the ground over the sill, a hand on the window frame, and on the grip as the leaf comes in.
    static void Guest(UPoseableMeshComponent& Body, const FTransform& Door, const TArray<FTransform>& Stood, const FTransform& Seat, const TArray<FTransform>& Sat, float In);
    // One line in the log while he holds the frame, if that is within reach, and stands on the leg by the street: how far the palm and that shoe are from their places.
    static void GuestFit(UPoseableMeshComponent& Body, const FTransform& Door, const TArray<FTransform>& Stood, bool bOut);

private:
    static bool Eligible(const APalmVehicle& Car, const ACharacter* Who, float Side);
    static bool Knows(const APalmVehicle& Car, const ACharacter* Who, float Side, bool bOut);
    static const UStaticMeshComponent* DoorAt(const APalmVehicle& Car, float Side);
    static FTransform LeafNow(const APalmVehicle& Car);         // the one he uses, as a door at the left
    static bool Plan(APalmVehicle& Car);
    static void Slide(APalmVehicle& Car, float U);
    static void Apply(APalmVehicle& Car, float T);
    static void Tail(APalmVehicle& Car, float U);
    static void Fit(APalmVehicle& Car, bool bNew);
    static void Measure(APalmVehicle& Car, float T, const TCHAR* Route);
    static void WorldTick(UWorld* World, ELevelTick Type, float DeltaSeconds);
    friend struct FPalmBoardNewBStart;
};
