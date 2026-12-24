#pragma once

#include "CoreMinimal.h"

class AActor;
class AGulfCharacter;
class APalmPed;
class USkeletalMeshComponent;
enum class EPalmRole : uint8;

namespace PalmPoliceLook
{

    int32 Value();
    inline bool On() { return Value() != 0; }

    int32 Body(int32 Preset, EPalmRole Role, const AGulfCharacter* Hero);

    void Dress(USkeletalMeshComponent* Outfit, EPalmRole Role, int32 Preset, int32 Body);

    /** Dresses everybody again who is in uniform here, for a switch was turned. How many. */
    int32 Anew();

    void RosterDone();

    void Reset();

    void Held(const APalmPed& Ped, const FVector& At, const FVector& Last, const FVector& Goal, const AActor* Pawn, const AGulfCharacter* Hero, float Contact);
}
