// What this project asks of a Mac is what a Mac draws. No header: nothing else needs to know.
//
// DefaultDeviceProfiles.ini asks for less there than the engine's full levels, and the frame rate is made of that. But the engine writes the levels of the moment
// into GameUserSettings.ini whenever a game is left in the ordinary way, and lays them over the profile at the next start. One run with -DP=MacFull, for a film,
// and from then on every game on that Mac draws at the price of a film, and nothing says why. The other way round a film is shot with the levels of somebody's
// game. No page here sets those levels, the quality in the settings is PalmQuality's own, so what the file says is never the player's wish: out it goes
// before the engine reads it.
//
// -PalmLevels=0 leaves it as the engine does it. palm.Levels goes to and fro while the game runs, if the file had anything to say.

#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/DelayedAutoRegister.h"
#include "Misc/Parse.h"

namespace PalmLevels
{
const TCHAR* const Section = TEXT("ScalabilityGroups");
TMap<FString, int32> Others;        // the levels that are not in force: the file's, and the profile's while palm.Levels is 0
bool bOwn = true;

void Go(IConsoleVariable* Switch)
{
    if ((Switch->GetInt() != 0) == bOwn) return;
    bOwn = !bOwn;
    FString Said;
    for (TPair<FString, int32>& Level : Others)
    {
        IConsoleVariable* const Variable = IConsoleManager::Get().FindConsoleVariable(*Level.Key);
        if (!Variable || Variable->GetInt() == Level.Value) continue;
        const int32 Was = Variable->GetInt();
        Variable->SetWithCurrentPriority(Level.Value);
        Said += FString::Printf(TEXT(" %s=%d>%d"), *Level.Key, Was, Variable->GetInt());
        Level.Value = Was;
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_LEVELS own=%d%s"), bOwn ? 1 : 0, Said.IsEmpty() ? TEXT(" nothing to change") : *Said);
}

TAutoConsoleVariable<int32> CVarLevels(TEXT("palm.Levels"), 1, TEXT("1 = the engine's quality levels are what the project's device profile asks for, whatever the last run left in GameUserSettings.ini. 0 = what that file says wins, as before."),
    FConsoleVariableDelegate::CreateStatic(&Go));

#if IS_MONOLITHIC && !IS_PROGRAM
FDelayedAutoRegisterHelper Begin(EDelayedRegisterRunPhase::IniSystemReady, []
{
    int32 Asked = 1;
    FParse::Value(FCommandLine::Get(), TEXT("-PalmLevels="), Asked);
    TArray<FString> Lines;
    if (Asked == 0 || !GConfig || !GConfig->GetSection(Section, Lines, GGameUserSettingsIni)) return;
    FString Said;
    for (const FString& Line : Lines)
    {
        FString Name, Value;
        if (!Line.Split(TEXT("="), &Name, &Value) || !Name.StartsWith(TEXT("sg.")) || Name == TEXT("sg.ResolutionQuality")) continue;
        Others.Add(Name, FCString::Atoi(*Value));
        Said += TEXT(" ") + Line;
    }
    GConfig->EmptySection(Section, GGameUserSettingsIni);
    UE_LOG(LogTemp, Display, TEXT("PALM_LEVELS own=1 left out:%s"), *Said);
});
#endif
}
