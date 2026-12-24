#pragma once

#include "CoreMinimal.h"
#include "PalmPose.h"
#include "PalmProp.h"

class AGulfCharacter;

// What he does with his hands while he plays by himself and nothing else goes on: he takes a picture of the sunset, claps for the musician, folds his arms, eats
// the ice cream he has bought. The poses and the things are those of the people in the street.
class FPalmAutoHands
{
public:
    /** Every frame while he plays by himself. Kept: of the owner, so that the shapes and paints stay alive. bGesture: he waves, and the arms are the clip's. */
    void Tick(AGulfCharacter& Hero, UObject& Owner, TArray<TObjectPtr<UObject>>& Kept, EPalmPose Pose, EPalmProp Prop, bool bGesture, double Clock);
    /** Empty hands, now. */
    void Drop(AGulfCharacter* Hero);

private:
    FPalmPropShop Shop;
    FPalmHeld Held;
    TWeakObjectPtr<AGulfCharacter> Whose;
    EPalmPose Shown = EPalmPose::None;
    double ShownAt = 0.;
    bool bTried = false;
};
