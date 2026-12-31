#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"

// Per local player. Remember the binding that actually went down, even if
// the pawn or screen changes before its physical button comes back up.
struct FPalmPadState
{
    TMap<FKey,FKey> Held;
    bool bActive = false;
    bool bDriving = false;
    bool bDriveAxes = false;
    bool bWaitForTriggers = false;
};
