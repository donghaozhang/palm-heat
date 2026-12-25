#pragma once

#include "CoreMinimal.h"
#include "Templates/Function.h"

class AGulfCharacter;

namespace PalmRun2SeamB
{

    int32 Bits();

    bool Early();

    void Shape(TFunctionRef<float*(const TCHAR*)> Key, float Speed, float DeltaSeconds, bool bComesIn, double Phase);

    double Longer();        // how much longer his steps are while he drives himself off (palm.Gait.Weight); 1 at any other time

    void Keys(AGulfCharacter& Hero, float Forward, float Turn);

    void Limit(AGulfCharacter& Hero, float DeltaSeconds);
}
