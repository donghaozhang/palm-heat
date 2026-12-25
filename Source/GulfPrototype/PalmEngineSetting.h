#pragma once

#include "CoreMinimal.h"
#include "HAL/IConsoleManager.h"

// A setting of the engine that a part of the game changes for a while, and what it was before that part touched it. Game thread only.
struct FPalmEngineSetting
{
    const TCHAR* const Name;
    FString Was, Set;

    /** With nullptr it gets back what was there. What somebody else wrote since is left alone, and so is what was typed at the console. */
    void Put(const TCHAR* Value)
    {
        IConsoleVariable* const Variable = IConsoleManager::Get().FindConsoleVariable(Name);
        if (!Variable) return;
        const FString Has = Variable->GetString();
        if (!Value)
        {
            if (!Set.IsEmpty() && Has == Set) Variable->Set(*Was, ECVF_SetByCode);
            Set.Reset();
            return;
        }
        if ((Variable->GetFlags() & ECVF_SetByMask) == ECVF_SetByConsole) return;
        if (Set.IsEmpty() || Has != Set) Was = Has;
        if (Has != Value) Variable->Set(Value, ECVF_SetByCode);
        Set = Variable->GetString();
    }

    /** What the engine has now. */
    FString Has() const
    {
        const IConsoleVariable* const Variable = IConsoleManager::Get().FindConsoleVariable(Name);
        return Variable ? Variable->GetString() : FString(TEXT("none"));
    }
};
