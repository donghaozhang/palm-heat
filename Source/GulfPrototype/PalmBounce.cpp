// What the light that comes back from the walls costs in every frame although nobody could tell the difference. No header: nothing else needs to know.
//
// The engine keeps a small photograph of every wall, a card, and lets the light bounce off those. Six things about it are settled here, each with its own
// switch; palm.Bounce.Thrift 0 hands all of them back as they were found.
//
// 1. Cards. The engine photographs the walls it already knows over and over, some forty in every frame, in case a colour has changed. Setting that up costs
//    as much for one card as for a hundred: .6 ms in every frame, for .002 million pixels. What changes the colours of this city are the lamps when it gets
//    dark or light, and the rain. So the round is made while a map arrives, after such a change, and once a minute for what is not known here.
//    A wall that comes into reach, or gets another material, is photographed at once, as before: that is not a round.
// 2. Glass. A second store of light, for panes that stand behind another pane: .7 ms at a crossing, by day as by night, and side by side two pictures do
//    not tell which has it. The foremost pane has its own reflections and keeps them; where these are switched off the store stays. Not together with
//    r.TranslucencyLightingVolume.MarkVoxels: the engine stops the game when that looks for the store and finds none, so the store is back at once.
// 3. Small. Things of less than so many texels get no card. Off: at 8 a puddle loses the orange it shows of the houses, for .1 ms.
// 4. Rays. Things that are seen from the camera under a smaller angle than this are left out of what the rays meet. For every step that sends rays the
//    thread that talks to the graphics chip has to name each of the things that a ray could meet: with fewer of them that thread is done earlier, too.
//    Off as well: at 2 degrees the same puddle loses a stripe of yellow. Wet streets are what this city is looked at for.
// 5. People. What a ray meets of somebody who walks is built anew in every frame, of the form that is seen: up to 190,000 triangles for each who is near.
//    A reflection in a puddle or in a door does not need them: so many steps coarser for the rays alone.
// 6. Bodies. The same work, shared out over several frames instead: so many thousand triangles take their new pose in one frame, those that have waited
//    longest first. Everybody stands where he is in every frame, only the pose the rays meet is some frames old. On a Mac the engine's clock for the
//    graphics chip leaves this step out: look at the time of the whole frame. Off until it is measured (g14p).

#include "PalmCityState.h"
#include "PalmEngineSetting.h"

#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/App.h"
#include "Misc/DelayedAutoRegister.h"

namespace
{
bool bAnew = true;      // a switch was turned: look at all of them
void Turned(IConsoleVariable*) { bAnew = true; }

TAutoConsoleVariable<int32> CVarThrift(TEXT("palm.Bounce.Thrift"), 1,
    TEXT("1 = the light from the walls leaves out what nobody sees (palm.Bounce.Cards, Glass, Small, Rays, People, Bodies), 0 = all as the engine does it. Followed while playing."),
    FConsoleVariableDelegate::CreateStatic(&Turned));
TAutoConsoleVariable<float> CVarCards(TEXT("palm.Bounce.Cards"), 60.f,
    TEXT("Seconds between two rounds in which the known walls are photographed anew; also after a change of light, rain or map. 0 = all the time, as the engine does it."),
    FConsoleVariableDelegate::CreateStatic(&Turned));
TAutoConsoleVariable<int32> CVarGlass(TEXT("palm.Bounce.Glass"), 0,
    TEXT("0 = panes behind other panes get no store of light of their own, 1 = they do, as before."), FConsoleVariableDelegate::CreateStatic(&Turned));
TAutoConsoleVariable<int32> CVarSmall(TEXT("palm.Bounce.Small"), 0,
    TEXT("Walls of fewer texels than this get no photograph; 0 = as before. 8 saves .1 ms and takes colour out of the puddles."), FConsoleVariableDelegate::CreateStatic(&Turned));
TAutoConsoleVariable<float> CVarRays(TEXT("palm.Bounce.Rays"), 0.f,
    TEXT("Rays do not meet what the camera sees under a smaller angle than this, in degrees; 0 = as before. 2 saves .1 to .7 ms and takes colour out of the puddles."),
    FConsoleVariableDelegate::CreateStatic(&Turned));

TAutoConsoleVariable<int32> CVarPeople(TEXT("palm.Bounce.People"), 0,
    TEXT("How many steps coarser than the form that is seen the rays meet people; 0 = the same, as before."), FConsoleVariableDelegate::CreateStatic(&Turned));
TAutoConsoleVariable<int32> CVarBodies(TEXT("palm.Bounce.Bodies"), 0,
    TEXT("How many thousand triangles of what the rays meet of people and cars take their new pose in one frame, in turn; 0 = all of them in every frame, as before."),
    FConsoleVariableDelegate::CreateStatic(&Turned));

constexpr float Round = 6.f;            // seconds until every card has had its turn, at 45 frames a second or more
constexpr float Arrival = 30.f;         // and while a map arrives, for its lamps and paints go on one after another
constexpr float DarkStep = .04f, WetStep = .1f;

FPalmEngineSetting Again{TEXT("r.LumenScene.SurfaceCache.CardCaptureRefreshFraction")}, Panes{TEXT("r.Lumen.TranslucencyReflections.RadianceCache")},
    Least{TEXT("r.LumenScene.SurfaceCache.CardMinResolution")}, Angle{TEXT("r.RayTracing.Culling.Angle")}, Folk{TEXT("r.RayTracing.Geometry.SkeletalMeshes.LODBias")},
    Poses{TEXT("r.RayTracing.DynamicGeometry.MaxUpdatePrimitivesPerFrame")};

TWeakObjectPtr<const UWorld> Known;
int32 Rounds = 0;
float DarkThen = -1.f, WetThen = -1.f;
double RoundEnds = 0., LastRound = 0.;
bool bInRound = true;
bool bGlassPut = false;
const TCHAR* Why = TEXT("start");

int32 ValueOf(const TCHAR* Name)
{
    const IConsoleVariable* const Variable = IConsoleManager::Get().FindConsoleVariable(Name);
    return Variable ? Variable->GetInt() : 0;
}

/** Whether the panes may do without. Asked again and again: the quality of the picture can switch the reflections of the foremost pane off. */
bool PanesMay()
{
    return CVarThrift.GetValueOnGameThread() && !CVarGlass.GetValueOnGameThread() && ValueOf(TEXT("r.Lumen.TranslucencyReflections.FrontLayer.Allow"))
        && !ValueOf(TEXT("r.TranslucencyLightingVolume.MarkVoxels"));
}

void PutPanes(IConsoleVariable*)
{
    const bool bMay = PanesMay();
    if (bMay == bGlassPut) return;
    bGlassPut = bMay;
    Panes.Put(bMay ? TEXT("0") : nullptr);
}

const UWorld* Playing()
{
    if (GEngine)
        for (const FWorldContext& Context : GEngine->GetWorldContexts())
            if (Context.World() && (Context.WorldType == EWorldType::Game || Context.WorldType == EWorldType::PIE)) return Context.World();
    return nullptr;
}

/** For how many seconds from now the walls are looked at anew because of something that may have changed their colour; 0: nothing did. */
float HasChanged(const UWorld& World)
{
    const float Dark = PalmCity::Dark(&World), Wet = PalmCity::Now(&World).Wet;
    const TCHAR* What = nullptr;
    const bool bArrived = Known.Get() != &World;
    if (bArrived) What = TEXT("map");
    else if (FMath::Abs(Dark - DarkThen) >= DarkStep || (Dark != DarkThen && (Dark <= 0.f || Dark >= 1.f))) What = TEXT("lamps");
    else if (FMath::Abs(Wet - WetThen) >= WetStep || (Wet != WetThen && Wet <= 0.f)) What = TEXT("rain");
    if (!What) return 0.f;
    Known = &World;
    DarkThen = Dark;
    WetThen = Wet;
    Why = What;
    return bArrived ? Arrival : Round;
}

bool Look(float)
{
    const UWorld* const World = Playing();
    if (!World) return true;
    const bool bOn = CVarThrift.GetValueOnGameThread() != 0;
    const float Every = CVarCards.GetValueOnGameThread();
    if (bAnew)
    {
        bAnew = false;
        const int32 Texels = CVarSmall.GetValueOnGameThread();
        const float Degrees = CVarRays.GetValueOnGameThread();
        const int32 Coarser = FMath::Clamp(CVarPeople.GetValueOnGameThread(), 0, 3);
        const int32 Thousands = FMath::Clamp(CVarBodies.GetValueOnGameThread(), 0, 100000);
        Least.Put(bOn && Texels > 0 ? *FString::FromInt(Texels) : nullptr);
        Angle.Put(bOn && Degrees > 0.f ? *FString::SanitizeFloat(Degrees) : nullptr);
        Folk.Put(bOn && Coarser > 0 ? *FString::FromInt(Coarser) : nullptr);
        Poses.Put(bOn && Thousands > 0 ? *FString::FromInt(Thousands * 1000) : nullptr);
        if (!bOn || Every <= 0.f) Again.Put(nullptr);
        bInRound = true;            // as the engine has it now: the next lines end it
        RoundEnds = 0.;
        UE_LOG(LogTemp, Display, TEXT("PALM_BOUNCE thrift=%d cards_every_s=%.0f glass=%d small=%d rays=%.1f people=%d bodies=%d was: refresh=%s glass=%s small=%s angle=%s people=%s bodies=%s"), bOn ? 1 : 0,
            Every, CVarGlass.GetValueOnGameThread(), Texels, Degrees, Coarser, Thousands, *Again.Was, *Panes.Was, *Least.Was, *Angle.Was, *Folk.Was, *Poses.Was);
    }
    PutPanes(nullptr);
    if (!bOn || Every <= 0.f) return true;

    const double Now = FPlatformTime::Seconds();
    if (const float For = HasChanged(*World); For > 0.f) RoundEnds = FMath::Max(RoundEnds, Now + For);
    else if (!bInRound && Now - LastRound > Every)
    {
        Why = TEXT("time");
        RoundEnds = Now + Round;
    }
    const bool bWant = Now < RoundEnds;
    if (bWant) LastRound = Now;
    if (bWant == bInRound) return true;
    bInRound = bWant;
    Again.Put(bWant ? nullptr : TEXT("0"));
    if (bWant) ++Rounds;
    UE_LOG(LogTemp, Verbose, TEXT("PALM_BOUNCE round=%d on=%d why=%s"), Rounds, bWant ? 1 : 0, Why);
    return true;
}

FAutoConsoleCommand Say(TEXT("palm.Bounce.Status"), TEXT("palm.Bounce.Status: one line on what the light from the walls leaves out now."), FConsoleCommandDelegate::CreateLambda([]
{
    UE_LOG(LogTemp, Display, TEXT("PALM_BOUNCE status thrift=%d in_round=%d rounds=%d last_why=%s refresh=%s glass=%s small=%s angle=%s people=%s bodies=%s"), CVarThrift.GetValueOnGameThread(), bInRound ? 1 : 0,
        Rounds, Why, *Again.Has(), *Panes.Has(), *Least.Has(), *Angle.Has(), *Folk.Has(), *Poses.Has());
}));

FDelayedAutoRegisterHelper Begin(EDelayedRegisterRunPhase::EndOfEngineInit, []
{
    if (GIsEditor || !FApp::CanEverRender()) return;
    if (IConsoleVariable* const Marks = IConsoleManager::Get().FindConsoleVariable(TEXT("r.TranslucencyLightingVolume.MarkVoxels")))
        Marks->OnChangedDelegate().AddStatic(&PutPanes);
    FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&Look), .25f);
});
}
