#include "Modules/ModuleManager.h"

#include "CoreGlobals.h"
#include "Logging/LogMacros.h"
#include "Misc/CommandLine.h"
#include "Misc/CoreMisc.h"
#include "Misc/Parse.h"

namespace
{

// What the 1.0.1 release puts on its own command line: no title page, the sunny look, 80 cars, the police, the tower
// that comes down, the Lido lobby, grenades from the car. docs/build.md has the same list without -PalmPlay.
const TCHAR* const GReleaseSwitches =
    TEXT(" -PalmPlay -PalmClipBlock=1 -PalmClipPolice=1 -PalmNight=1 -PalmLookPreset=RefDay -PalmClipHud=0 -PalmClipNoMap=0")
    TEXT(" -PalmClipPoliceGlow=0.45 -PalmClipPoliceLight=0.08 -PalmClipPoliceHead=0.25")
    TEXT(" -PalmPoliceSwatHoldMin=750 -PalmPoliceSwatHoldMax=1350 -PalmPoliceSwatBrake=1400")
    TEXT(" -PalmPoliceSwatMotor=1800 -PalmPoliceSwatTop=3600 -PalmPoliceSwatStand=2100")
    TEXT(" -PalmTrafficPaces=1 -PalmTrafficCount=80 -PalmTrafficCap=80 -PalmTrafficTurns=2 -PalmBeachLoops=1 -PalmBeachBothWays=1")
    TEXT(" -PalmOursPaint=A -PalmOursNames=1 -PalmOursSigns=1 -PalmOursWardrobe=S60 -PalmOursCast=1")
    TEXT(" -PalmStartPreset=now -PalmOursHero=3 -PalmBoardNew=b -PalmBoardView=23 -PalmOursShapes=1 -PalmOursFar=1")
    TEXT(" -PalmHotelNew=1 -PalmHotelNewCollapse=1 -PalmHotelLobby=1 -PalmCarWreck=1 -PalmCarGrenade=1");

}

class FPalmGameModule : public FDefaultGameModuleImpl
{
public:
    virtual void StartupModule() override
    {
        // Only a game being played (packaged, or the editor's program with -game): the editor and commandlets keep their line.
        if (!IsRunningGame() || IsRunningCommandlet()) return;

        // -PalmBare leaves them all off: some switches do things by being there at all, whatever their value.
        const bool bBare = FParse::Param(FCommandLine::Get(), TEXT("PalmBare"));

        // They go to the end: FParse takes the first of two equal switches, so one the player gives himself wins.
        if (!bBare) FCommandLine::Append(GReleaseSwitches);
        UE_LOG(LogTemp, Display, TEXT("PALM_START release switches %s"), bBare ? TEXT("left off (-PalmBare)") : GReleaseSwitches);
    }
};

IMPLEMENT_PRIMARY_GAME_MODULE(FPalmGameModule, GulfPrototype, "GulfPrototype");
