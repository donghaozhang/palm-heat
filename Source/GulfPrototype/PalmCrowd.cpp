#include "PalmCrowd.h"
#include "PalmPed.h"
#include "PalmPopulation.h"
#include "GulfCharacter.h"
#include "PHPedMap.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UnrealClient.h"
#if PLATFORM_LINUX
#include <dlfcn.h>
#endif

struct FPalmCrowdState
{
    TWeakObjectPtr<APalmPed> Ped;
    int32 Preset = INDEX_NONE;
    FVector Home0 = FVector::ZeroVector;
    FVector Along0 = FVector::ForwardVector;
    bool bAway = false;
    bool bPlain = true;
    bool bWalking = false;
    bool bWaypoint = false;
    FVector Planned = FVector::ZeroVector;
    int32 Lane = INDEX_NONE;
    float Dir = 1.f;
    float Side = 60.f;
    double NextCheck = 0., HiddenSince = 0., AwaySince = 0., StillSince = 0., WaySince = 0.;
    FVector StillRef = FVector::ZeroVector;
    float WayRef = 0.f;
    bool bCounted8 = false;
    double TurnedAt = -1000.;
    double ThoughtAt = 0.;
    bool bHeld = false;
    bool bExtra = false;
    float Slack = 0.f;
    double NextRoom = 0.;
    FVector PlaceRef = FVector::ZeroVector;
    double PlaceSince = 0.;
    double TwinTurnAt = -1000.;
    bool bStart = false;
    float Side0 = 60.f;
    bool bMoved = false;
    double RoomUntil = 0.;
    double NextDodge = 0., DodgeUntil = 0.;
    FVector DodgeDir = FVector::ZeroVector;
    bool bOnRoad = false;
};

namespace
{
DEFINE_LOG_CATEGORY_STATIC(LogPalmPeople, Log, All);

TAutoConsoleVariable<int32> CVarPalmPeople(TEXT("palm.People"), 0,
    TEXT("0: the 60 walkers exactly as the game places them (the build as it was). 1: the 28 residents are kept round the player ")
    TEXT("(24 to 88 m, never woken in view, put away beyond 112 m unseen) and walk long stretches along the sidewalk. ")
    TEXT("Start switch -PalmPeople=0|1."));
TAutoConsoleVariable<int32> CVarPalmPeopleRing(TEXT("palm.People.Ring"), 28,
    TEXT("palm.People 1: how many residents are awake round the player at most (28 = today's residents; more needs palm.People.Count). Start switch -PalmPeopleRing=."));
TAutoConsoleVariable<int32> CVarPalmPeopleCount(TEXT("palm.People.Count"), 88,
    TEXT("How many walkers a session has when it STARTS with palm.People 1 (60 = today's; 88 = 28 more residents, second wearers of a preset, ")
    TEXT("made hidden right after the roster). Read once, at the start. Start switch -PalmPeopleCount=."));
TAutoConsoleVariable<float> CVarPalmPeopleBudget(TEXT("palm.People.Budget"), 0.f,
    TEXT("palm.People 1: 0 = off. Above 0: the governor of the Unity game: ")
    TEXT("a frame that costs more than this many ms (frame time without the wait for a frame-rate cap) thins the ring step by step down ")
    TEXT("to 30/48 of it; below two thirds of it the ring grows back."));

TAutoConsoleVariable<float> CVarPalmPeopleNear(TEXT("palm.People.Near"), 2400.f, TEXT("palm.People 1: nobody is woken nearer to the player than this (cm)."));
TAutoConsoleVariable<float> CVarPalmPeopleFar(TEXT("palm.People.Far"), 8800.f, TEXT("palm.People 1: nobody is woken further from the player than this (cm)."));
TAutoConsoleVariable<float> CVarPalmPeopleGone(TEXT("palm.People.Gone"), 11200.f, TEXT("palm.People 1: a resident further than this is put away when nobody sees him (cm); 40 m further in any case."));
TAutoConsoleVariable<float> CVarPalmPeopleMid(TEXT("palm.People.Mid"), 5500.f, TEXT("palm.People 1: a resident further than this who has been out of view for 14 s is put away with one chance in ten per half second (cm)."));
TAutoConsoleVariable<float> CVarPalmPeopleZoneBonus(TEXT("palm.People.ZoneBonus"), 3.f, TEXT("palm.People 1: the sidewalk the player is on or near counts this many times when a place is chosen."));
TAutoConsoleVariable<float> CVarPalmPeopleZoneReach(TEXT("palm.People.ZoneReach"), 800.f, TEXT("palm.People 1: 'near' for palm.People.ZoneBonus (cm from the sidewalk's rectangle)."));
TAutoConsoleVariable<float> CVarPalmPeopleSeenFrom(TEXT("palm.People.SeenFrom"), 0.f,
    TEXT("palm.People 1: 0 = nobody is ever woken in view after the first fill (the reference's rule). Above 0: a place in view is taken when it is at least this far from the player (cm): small figures appear far down a straight street."));

TAutoConsoleVariable<float> CVarPalmPeopleStartClear(TEXT("palm.People.StartClear"), 0.f,
    TEXT("THE START RULE: until the player has moved 30 m from where the session began, no resident's way leads within 2 m of him or of the line from him to his camera ")
    TEXT("(the residents the game places at his start keep the game's own stops, but never such a way). 0 = the rule runs only together with the ring (palm.People 1), ")
    TEXT("as in state S2. 1 = it ALSO runs with palm.People 0 (the ring off). A value of 50 or more: on, ")
    TEXT("and that many cm instead of 200. Below 0: off, also with the ring. Ini StartClear=, start switch -PalmPeopleStartClear=."));

TAutoConsoleVariable<int32> CVarPalmPeopleNoHeroLook(TEXT("palm.People.NoHeroLook"), 0,
    TEXT("NOBODY ON THE STREET WEARS THE PLAYER'S LOOK, ring on or off. Read when a session's roster is made: 1 = the walker whose preset is the look the player wears ")
    TEXT("(read from the player himself: his applied preset and the meshes his body shows) gets the preset of the walker who lives furthest from him instead. ")
    TEXT("0 = the roster as the game makes it (one walker wears the player's look). Ini NoHeroLook=, start switch -PalmPeopleNoHeroLook=."));

TAutoConsoleVariable<int32> CVarPalmPeopleNoRoadWay(TEXT("palm.People.NoRoadWay"), 0,
    TEXT("NO WALKER'S WAY RUNS ALONG A ROADWAY, ring on or off. Read when a session's roster is made: 1 = a walker whose way (his place and the stretch he paces to either side of it) ")
    TEXT("touches a carriageway is placed so that it does not: slid back along its own line when only its end reaches over a kerb (up to 2.5 m), else laid along the nearest sidewalk, the same length. ")
    TEXT("0 = the roster's places as the game makes them (seven ways touch a carriageway, one ends in the middle of a driving lane). Ini NoRoadWay=, start switch -PalmPeopleNoRoadWay=."));

TAutoConsoleVariable<int32> CVarPalmPeopleDouble(TEXT("palm.People.Double"), 0,
    TEXT("palm.People 1: 0 = the resident who wears the player's own outfit stays away while the ring is on (he would walk beside his double). 1 = he walks with the others."));

TAutoConsoleVariable<int32> CVarPalmPeopleRoom(TEXT("palm.People.Room"), 2,
    TEXT("palm.People 1: how a resident makes room for the player and for the place before his camera. 0 = not at all. 1 = the rule of state S2 ")
    TEXT("(only who walks towards him, from 15 m, 95 and 110 cm, nothing when no line is free). 2 = also who he comes up to from behind, earlier ")
    TEXT("when he runs (by the time to meet), 110 cm from his line and 135 cm from the place before the lens, and the best line there is when none is free."));
TAutoConsoleVariable<int32> CVarPalmPeopleStartFront(TEXT("palm.People.StartFront"), 1,
    TEXT("palm.People 1, until the player has moved 30 m from where the session began: 1 = a resident who comes from the front, in his view, walks past him by the ")
    TEXT("room rule (palm.People.Room 2) and turns round only within 1 m; who comes from behind the camera and the three start residents keep palm.People.StartClear. ")
    TEXT("0 = everybody turns round before palm.People.StartClear (state S2)."));
TAutoConsoleVariable<int32> CVarPalmPeopleTwins(TEXT("palm.People.Twins"), 1,
    TEXT("palm.People 1: 1 = a resident within 35 m of an awake walker in the same outfit is put away when nobody sees him and turns round when he ")
    TEXT("walks towards that walker. 0 = look-alikes are kept apart only when somebody is woken (state S2)."));

TAutoConsoleVariable<int32> CVarPalmPeopleCar(TEXT("palm.People.Car"), 1,
    TEXT("palm.People 1, state e7a: 1 = (a) a resident within 2.2 s of the nose of the player's moving car and within its width steps aside at the game's flee pace, ")
    TEXT("(b) nobody is woken within 3 s + 15 m ahead of that car, 4.5 m to either side, (c) sidewalks only: a side step of the game that would end on a carriageway, ")
    TEXT("beyond the lane's end or outside the sidewalk is mirrored or becomes a turn, a wake place has the sidewalk's own floor, a strolling resident found on a ")
    TEXT("carriageway walks back to his line. 2 = 1 + state e7b: A STEP ASIDE NEVER ENDS OFF HIS SIDEWALK (as far as the sidewalk reaches to that side, or to the ")
    TEXT("other side when that ends further from the car's line and there is time, or he stays), and the stretch rule only for a resident within 27 degrees of ")
    TEXT("the car's line. 0 = the ring without these. Ini Car=, start switch -PalmPeopleCar=."));

TAutoConsoleVariable<int32> CVarPalmPeopleSight(TEXT("palm.People.Sight"), 0,
    TEXT("palm.People 1, state e7c: 1 = nobody is woken or put away where the camera sees him NOW OR WITHIN THE NEXT SECOND AT HIS PRESENT PACE (his car's when he ")
    TEXT("drives): the place is tested from where the camera is, a frame on, a quarter, a half and a whole second on, by five lines to the body (head, hips, feet, ")
    TEXT("35 cm to either side at chest height), at any distance. 0 = two lines from where the camera is (state S5). Ini Sight=, start switch -PalmPeopleSight=."));

TAutoConsoleVariable<int32> CVarPalmPeopleLaneEnd(TEXT("palm.People.LaneEnd"), 0,
    TEXT("palm.People 1: 1 = the lanes end where the level's sidewalk ends (its own floor, read once when the ring comes on), a resident's stretch never ends past his ")
    TEXT("lane's end, a goal never lies past it, and no blocked place is remembered within 1.5 m of a lane's end or by a walker who stands off the sidewalk (the kerb ")
    TEXT("shuttle at Palm Street). 2 = 1 + 'a new stretch under 3 m becomes the lane's own end' (a resident then walks into a blocked place ")
    TEXT("again and again and stood 61 s at the vendor's cart: NOT PROPOSED). 0 = the planning of state S5. Ini LaneEnd=, start switch -PalmPeopleLaneEnd=."));

constexpr float kMidHide = 14.f;
constexpr float kApart = 220.f;
constexpr float kTwinApart = 3500.f;
constexpr float kHeldUntil = 3000.f;
constexpr float kStartFront = 100.f;
constexpr float kHeldJoin = 300.f;
constexpr float kJump = 3000.f;
constexpr float kFillNear = 1000.f, kFillSeen = 4000.f;
constexpr float kViewFar = 15000.f, kViewMargin = 130.f;
constexpr float kCarSlow = 250.f;
constexpr float kCarLook = 2.2f, kCarBody = 34.f;
bool GCarRule = false;
bool GCarBand = false;
bool GSight = false;
bool GLaneEnd = false;
bool GLaneEndFull = false;
constexpr float kCarCone = .5f;
float GSpawnNear = 2400.f, GSpawnFar = 8800.f, GDespawnFar = 11200.f, GMidFar = 5500.f, GZoneBonus = 3.f, GZoneReach = 800.f, GSeenFrom = 0.f, GStartClear = 200.f;

struct FLane
{
    const char* Name = "";
    bool bNorth = true;
    bool bCurve = false;
    float Fixed = 0.f;
    float U0 = 0.f, U1 = 0.f;
    float A0 = 0.f, A1 = 0.f;
    float Half = 60.f;
    float Weight = 1.f;

    struct FBlock { float U = 0.f, Dir = 1.f; double Until = 0.; };
    TArray<FBlock, TInlineAllocator<4>> Blocks;
    float CentreAt(float U) const { return bCurve ? PHPedMap::PromenadeX(U * .01f) * 100.f : Fixed; }
    float AlongOf(const FVector& P) const { return bNorth ? P.X : P.Y; }
    float AcrossOf(const FVector& P) const { return bNorth ? P.Y - CentreAt(P.X) : P.X - Fixed; }

    FVector2D Point(float U, float V) const { return bNorth ? FVector2D(U, CentreAt(U) + V) : FVector2D(Fixed + V, U); }
    FVector Heading(float Dir) const { return bNorth ? FVector(Dir, 0, 0) : FVector(0, Dir, 0); }

    float Line(float Dir, float Side) const { return (bNorth ? Dir : -Dir) * Side; }
};
TArray<FLane> GLanes;

bool Walkable(float UnityX, float UnityZ)
{
    return !PHPedMap::IsCarriageway(UnityX, UnityZ) && !PHPedMap::OnLawn(UnityX, UnityZ) && !PHPedMap::NearHelipad(UnityX, UnityZ);
}

void BuildLanes()
{
    if (!GLanes.IsEmpty()) return;

    static const char* const Strips[] = { "ocean_w_sidewalk", "ocean_e_sidewalk", "promenade", "collins_e_sidewalk", "collins_w_sidewalk",
        "baywalk", "pier", "cross", "cross_w", "bayroad_e" };
    PHPedMap::FZone Zones[PHPedMap::kMaxZones];
    const int32 Count = PHPedMap::BuildZones(Zones);
    for (int32 I = 0; I < Count; ++I)
    {
        const PHPedMap::FZone& Z = Zones[I];
        const std::string_view Name(Z.Name);
        const char* Known = nullptr;
        for (const char* S : Strips) if (Name == std::string_view(S)) Known = S;
        if (!Known) continue;
        const bool bNorth = (Z.Z1 - Z.Z0) > (Z.X1 - Z.X0);
        const bool bCurve = std::string_view(Known) == "promenade";
        const bool bPier = std::string_view(Known) == "pier";

        float L0 = bNorth ? Z.Z0 : Z.X0, L1 = bNorth ? Z.Z1 : Z.X1;
        const float C0 = bNorth ? Z.X0 : Z.Z0, C1 = bNorth ? Z.X1 : Z.Z1;
        if (bPier) { L0 = FMath::Max(L0, ph::map::PierX0 + 2.f); L1 = FMath::Min(L1, ph::map::PierHead.xMin() - 2.f); }
        const float Mid = (C0 + C1) * .5f;

        const float Half = FMath::Clamp(((bCurve ? 2.f * PHPedMap::kPromHalf : C1 - C0) * .5f - 1.25f) * 100.f, 40.f, 80.f);

        const float StepM = .5f;
        float RunStart = 0.f; bool bIn = false;
        for (float A = L0; ; A += StepM)
        {
            const bool bEnd = A > L1;
            const float AA = FMath::Min(A, L1);
            const float Cx = bCurve ? PHPedMap::PromenadeX(AA) : Mid;
            const bool bOk = !bEnd && (bNorth ? Walkable(Cx, AA) : Walkable(AA, Cx));
            if (bOk && !bIn) { bIn = true; RunStart = AA; }
            else if (!bOk && bIn)
            {
                bIn = false;
                const float E0 = RunStart + 1.f, E1 = AA - StepM - 1.f;
                if (E1 - E0 >= 12.f)
                {
                    FLane L;
                    L.Name = Known; L.bNorth = bNorth; L.bCurve = bCurve; L.Fixed = Mid * 100.f;
                    L.U0 = E0 * 100.f; L.U1 = E1 * 100.f; L.A0 = C0 * 100.f; L.A1 = C1 * 100.f; L.Half = Half; L.Weight = Z.Weight;
                    GLanes.Add(L);
                }
            }
            if (bEnd) break;
        }
    }
}

float LaneWeight(const FLane& L, const FVector& Around, float Reach)
{
    const float Fa = L.AlongOf(Around), Fc = L.bNorth ? Around.Y : Around.X;
    const float A0 = FMath::Max(L.U0, Fa - Reach), A1 = FMath::Min(L.U1, Fa + Reach);
    const float C0 = FMath::Max(L.A0, Fc - Reach), C1 = FMath::Min(L.A1, Fc + Reach);
    if (A1 <= A0 || C1 <= C0) return 0.f;

    const float La = (A1 - A0) * .01f, Lc = (C1 - C0) * .01f;
    float W = L.Weight * FMath::Sqrt(FMath::Max(La, Lc) * FMath::Min(8.f, FMath::Min(La, Lc)));
    const float Da = FMath::Max3(L.U0 - Fa, 0.f, Fa - L.U1), Dc = FMath::Max3(L.A0 - Fc, 0.f, Fc - L.A1);
    if (Da * Da + Dc * Dc <= GZoneReach * GZoneReach) W *= GZoneBonus;
    return W;
}

int32 NearestLane(const FVector& P)
{
    int32 Best = INDEX_NONE; float BestSq = TNumericLimits<float>::Max();
    for (int32 I = 0; I < GLanes.Num(); ++I)
    {
        const FLane& L = GLanes[I];
        const float U = FMath::Clamp(L.AlongOf(P), L.U0, L.U1);
        const FVector2D C = L.Point(U, 0.f);
        const float Sq = FMath::Square(float(P.X) - float(C.X)) + FMath::Square(float(P.Y) - float(C.Y));
        if (Sq < BestSq) { BestSq = Sq; Best = I; }
    }
    return Best;
}

bool OffLane(const FLane& L, const FVector& P)
{
    const float U = L.AlongOf(P);
    return U < L.U0 - 300.f || U > L.U1 + 300.f || FMath::Abs(L.AcrossOf(P)) > L.Half + 250.f;
}

bool OnBand(const FLane& L, const FVector& P)
{
    const float U = L.AlongOf(P);
    if (U < L.U0 - 60.f || U > L.U1 + 60.f) return false;
    const float HalfBand = L.bCurve ? PHPedMap::kPromHalf * 100.f : (L.A1 - L.A0) * .5f;
    if (FMath::Abs(L.AcrossOf(P)) > HalfBand - kCarBody) return false;
    return Walkable(float(P.Y) * .01f, float(P.X) * .01f);
}

bool OwnFloor(const UWorld* World, double X, double Y)
{
    const float Mx = float(Y) * .01f, Mz = float(X) * .01f;
    if (!World || !PHPedMap::OnStreetGrid(Mx, Mz)) return true;
    const float Expect = PHPedMap::GroundY(Mx, Mz) * 100.f;
    FHitResult Floor;
    const FCollisionQueryParams Params(SCENE_QUERY_STAT(PalmCrowdFloor), false);
    if (!World->LineTraceSingleByObjectType(Floor, FVector(X, Y, Expect + 200.f), FVector(X, Y, Expect - 200.f), FCollisionObjectQueryParams(ECC_WorldStatic), Params)) return true;
    return Floor.ImpactPoint.Z >= Expect - 8.f;
}

bool GLanesTrimmed = false;
void TrimLanes(const UWorld* World)
{
    if (GLanesTrimmed || !World) return;
    GLanesTrimmed = true;
    int32 Cut = 0;
    for (int32 I = 0; I < GLanes.Num(); ++I)
    {
        FLane& L = GLanes[I];
        auto Ok = [&](float U)
        {
            for (const float V : { 0.f, L.Half, -L.Half })
            {
                const FVector2D P = L.Point(U, V);
                if (!OwnFloor(World, P.X, P.Y)) return false;
            }
            return true;
        };
        const float Was0 = L.U0, Was1 = L.U1;
        float U = Was0;
        while (U < Was0 + 1200.f && U < Was1 - 1200.f && !Ok(U)) U += 25.f;
        if (U > Was0 && Ok(U)) L.U0 = U + 50.f;
        U = Was1;
        while (U > Was1 - 1200.f && U > L.U0 + 1200.f && !Ok(U)) U -= 25.f;
        if (U < Was1 && Ok(U)) L.U1 = U - 50.f;
        if (L.U0 != Was0 || L.U1 != Was1)
        {
            ++Cut;
            UE_LOG(LogPalmPeople, Display, TEXT("PALM_PEOPLE lane_end lane=%d name=%s along=%s was=(%.0f,%.0f) now=(%.0f,%.0f) centre=%.0f"), I, ANSI_TO_TCHAR(L.Name), L.bNorth ? TEXT("x") : TEXT("y"), Was0, Was1, L.U0, L.U1, L.Fixed);
        }
    }
    UE_LOG(LogPalmPeople, Display, TEXT("PALM_PEOPLE lane_end state=done lanes=%d cut=%d"), GLanes.Num(), Cut);
}

struct FView
{
    bool bValid = false;
    FVector Loc = FVector::ZeroVector;
    FRotator Rot = FRotator::ZeroRotator;
    float TanH = 1.f, TanV = .5625f;
};

FView ReadView(const APlayerController* PC)
{
    FView V;
    if (!PC || !PC->PlayerCameraManager) return V;
    V.Loc = PC->PlayerCameraManager->GetCameraLocation();
    V.Rot = PC->PlayerCameraManager->GetCameraRotation();
    float Aspect = 16.f / 9.f;
    if (GEngine && GEngine->GameViewport && GEngine->GameViewport->Viewport)
    {
        const FIntPoint Size = GEngine->GameViewport->Viewport->GetSizeXY();
        if (Size.X > 0 && Size.Y > 0) Aspect = float(Size.X) / float(Size.Y);
    }
    if (const ULocalPlayer* const Man = PC->GetLocalPlayer(); Man && Man->Size.X > 0. && Man->Size.Y > 0.) Aspect *= float(Man->Size.X / Man->Size.Y);       // the part of the window that is his: with palm.Twin 1 two cameras share it
    V.TanH = FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(PC->PlayerCameraManager->GetFOVAngle(), 5.f, 170.f)) * .5f);
    V.TanV = V.TanH / Aspect;
    V.bValid = true;
    return V;
}

bool InView(const FView& V, const FVector& Centre, float MaxDist = kViewFar)
{
    if (!V.bValid) return false;
    if (FVector::DistSquared(Centre, V.Loc) > FMath::Square(double(MaxDist))) return false;
    const FVector Local = V.Rot.UnrotateVector(Centre - V.Loc);
    if (Local.X < -kViewMargin) return false;
    const double Depth = FMath::Max(Local.X, 0.);
    return FMath::Abs(Local.Y) <= Depth * V.TanH + kViewMargin && FMath::Abs(Local.Z) <= Depth * V.TanV + kViewMargin;
}

bool Sees(const UWorld* World, const FView& V, const FVector& Centre)
{
    if (!InView(V, Centre)) return false;
    const FCollisionQueryParams Params(SCENE_QUERY_STAT(PalmCrowdSight), false);
    const FCollisionObjectQueryParams Level(ECC_WorldStatic);
    return !World->LineTraceTestByObjectType(V.Loc, Centre + FVector(0, 0, 70), Level, Params)
        || !World->LineTraceTestByObjectType(V.Loc, Centre + FVector(0, 0, -20), Level, Params);
}

enum class EOrder : uint8 { None, Enrol, PutAway, Wake, Turn, Advance, Restore, Clear, Release, Dodge };
struct FOrder
{
    EOrder Kind = EOrder::None;
    TSharedPtr<FPalmCrowdState> State;
    FVector Place = FVector::ZeroVector;
    int32 Lane = INDEX_NONE;
    float Dir = 1.f, Side = 60.f;
    float Rest = 0.f;
    bool bArrive = false;
    bool bShift = false;
    bool bBack = false;
    bool bJoin = false;
    bool bHome = false;
    FVector Stay = FVector::ZeroVector;
};
FOrder GOrder;
bool GLive = false;
bool GStartOnly = false;
bool GStartDone = false;
bool GEverLive = false;
bool GStartRead = false;
int32 GExtraWanted = 0;
TSet<const APalmPed*> GExtras;
FRandomStream GPlanRng(20261120);

struct FEngineTimes
{
    const uint32* GameCycles = nullptr;
    uint32 (*GpuCycles)(uint32) = nullptr;
    bool bLooked = false, bSaid = false;
    void Look()
    {
        if (bLooked) return;
        bLooked = true;
#if PLATFORM_LINUX
        GameCycles = static_cast<const uint32*>(dlsym(RTLD_DEFAULT, "GGameThreadTime"));
        GpuCycles = reinterpret_cast<uint32 (*)(uint32)>(dlsym(RTLD_DEFAULT, "_Z20RHIGetGPUFrameCyclesj"));
#endif
    }
    float GameMs() const { return GameCycles ? FPlatformTime::ToMilliseconds(*GameCycles) : -1.f; }
    float GpuMs() const { return GpuCycles ? FPlatformTime::ToMilliseconds(GpuCycles(0)) : -1.f; }
};
FEngineTimes GEngineTimes;

void ReadStart()
{
    if (GStartRead) return;
    GStartRead = true;

    const UPalmPeopleSettings* File = GetDefault<UPalmPeopleSettings>();
    CVarPalmPeople->Set(File->Enabled != 0 ? 1 : 0, ECVF_SetByProjectSetting);
    CVarPalmPeopleRing->Set(FMath::Clamp(File->Ring, 0, 120), ECVF_SetByProjectSetting);
    CVarPalmPeopleCount->Set(FMath::Clamp(File->Count, 60, 120), ECVF_SetByProjectSetting);
    CVarPalmPeopleDouble->Set(File->Double != 0 ? 1 : 0, ECVF_SetByProjectSetting);
    CVarPalmPeopleBudget->Set(FMath::Max(0.f, File->Budget), ECVF_SetByProjectSetting);
    CVarPalmPeopleSeenFrom->Set(FMath::Max(0.f, File->SeenFrom), ECVF_SetByProjectSetting);
    CVarPalmPeopleRoom->Set(FMath::Clamp(File->Room, 0, 2), ECVF_SetByProjectSetting);
    CVarPalmPeopleTwins->Set(File->Twins != 0 ? 1 : 0, ECVF_SetByProjectSetting);
    CVarPalmPeopleStartFront->Set(File->StartFront != 0 ? 1 : 0, ECVF_SetByProjectSetting);
    CVarPalmPeopleStartClear->Set(File->StartClear, ECVF_SetByProjectSetting);
    CVarPalmPeopleNoHeroLook->Set(File->NoHeroLook != 0 ? 1 : 0, ECVF_SetByProjectSetting);
    CVarPalmPeopleNoRoadWay->Set(FMath::Clamp(File->NoRoadWay, 0, 2), ECVF_SetByProjectSetting);
    CVarPalmPeopleCar->Set(FMath::Clamp(File->Car, 0, 2), ECVF_SetByProjectSetting);
    CVarPalmPeopleSight->Set(File->Sight != 0 ? 1 : 0, ECVF_SetByProjectSetting);
    CVarPalmPeopleLaneEnd->Set(FMath::Clamp(File->LaneEnd, 0, 2), ECVF_SetByProjectSetting);
    int32 Value = 0;
    const bool bLine = FParse::Value(FCommandLine::Get(), TEXT("-PalmPeople="), Value);
    if (bLine) CVarPalmPeople->Set(Value != 0 ? 1 : 0, ECVF_SetByCommandline);
    int32 Ring = 0, Count = 0;
    if (FParse::Value(FCommandLine::Get(), TEXT("-PalmPeopleRing="), Ring)) CVarPalmPeopleRing->Set(FMath::Clamp(Ring, 0, 120), ECVF_SetByCommandline);
    if (FParse::Value(FCommandLine::Get(), TEXT("-PalmPeopleCount="), Count)) CVarPalmPeopleCount->Set(FMath::Clamp(Count, 60, 120), ECVF_SetByCommandline);
    float StartClear = 0.f;
    if (FParse::Value(FCommandLine::Get(), TEXT("-PalmPeopleStartClear="), StartClear)) CVarPalmPeopleStartClear->Set(StartClear, ECVF_SetByCommandline);
    int32 NoHeroLook = 0;
    const bool bLookLine = FParse::Value(FCommandLine::Get(), TEXT("-PalmPeopleNoHeroLook="), NoHeroLook);
    if (bLookLine) CVarPalmPeopleNoHeroLook->Set(NoHeroLook != 0 ? 1 : 0, ECVF_SetByCommandline);
    int32 NoRoadWay = 0;
    const bool bRoadLine = FParse::Value(FCommandLine::Get(), TEXT("-PalmPeopleNoRoadWay="), NoRoadWay);
    if (bRoadLine) CVarPalmPeopleNoRoadWay->Set(FMath::Clamp(NoRoadWay, 0, 2), ECVF_SetByCommandline);
    int32 CarRule = 0, Sight = 0, LaneEnd = 0;
    if (FParse::Value(FCommandLine::Get(), TEXT("-PalmPeopleCar="), CarRule)) CVarPalmPeopleCar->Set(FMath::Clamp(CarRule, 0, 2), ECVF_SetByCommandline);
    if (FParse::Value(FCommandLine::Get(), TEXT("-PalmPeopleSight="), Sight)) CVarPalmPeopleSight->Set(Sight != 0 ? 1 : 0, ECVF_SetByCommandline);
    if (FParse::Value(FCommandLine::Get(), TEXT("-PalmPeopleLaneEnd="), LaneEnd)) CVarPalmPeopleLaneEnd->Set(FMath::Clamp(LaneEnd, 0, 2), ECVF_SetByCommandline);

    GExtraWanted = CVarPalmPeople.GetValueOnGameThread() != 0 ? FMath::Clamp(CVarPalmPeopleCount.GetValueOnGameThread() - 60, 0, 60) : 0;
    UE_LOG(LogPalmPeople, Display, TEXT("PALM_PEOPLE start value=%d from=%s ring=%d count=%d extra=%d room=%d twins=%d budget_ms=%.0f start_clear=%.0f"), CVarPalmPeople.GetValueOnGameThread(), bLine ? TEXT("command-line") : TEXT("config"),
        CVarPalmPeopleRing.GetValueOnGameThread(), CVarPalmPeopleCount.GetValueOnGameThread(), GExtraWanted, CVarPalmPeopleRoom.GetValueOnGameThread(), CVarPalmPeopleTwins.GetValueOnGameThread(),
        CVarPalmPeopleBudget.GetValueOnGameThread(), CVarPalmPeopleStartClear.GetValueOnGameThread());

    if (CVarPalmPeopleNoHeroLook.GetValueOnGameThread() != 0)
        UE_LOG(LogPalmPeople, Display, TEXT("PALM_PEOPLE no_hero_look value=1 from=%s"), bLookLine ? TEXT("command-line") : TEXT("config"));
    if (CVarPalmPeopleNoRoadWay.GetValueOnGameThread() != 0)
        UE_LOG(LogPalmPeople, Display, TEXT("PALM_PEOPLE no_road_way value=%d from=%s"), CVarPalmPeopleNoRoadWay.GetValueOnGameThread(), bRoadLine ? TEXT("command-line") : TEXT("config"));

    if (CVarPalmPeople.GetValueOnGameThread() != 0)
        UE_LOG(LogPalmPeople, Display, TEXT("PALM_PEOPLE ring_rules car=%d sight=%d lane_end=%d"), CVarPalmPeopleCar.GetValueOnGameThread(), CVarPalmPeopleSight.GetValueOnGameThread(),
            CVarPalmPeopleLaneEnd.GetValueOnGameThread());
}

FView TurnedOn(const FView& Now, const FView& Before, float Seconds)
{
    FView V = Now;
    if (!Now.bValid || !Before.bValid || Seconds <= 0.f) return V;
    const float Lead = .33f / Seconds;
    V.Rot.Yaw += FMath::Clamp(FRotator::NormalizeAxis(Now.Rot.Yaw - Before.Rot.Yaw) * Lead, -50.f, 50.f);
    V.Rot.Pitch = FMath::Clamp(Now.Rot.Pitch + FMath::Clamp(FRotator::NormalizeAxis(Now.Rot.Pitch - Before.Rot.Pitch) * Lead, -25.f, 25.f), -89.f, 89.f);
    return V;
}

struct FRing
{
    TWeakObjectPtr<UWorld> World;
    TArray<TSharedPtr<FPalmCrowdState>> Residents;
    TMap<const APalmPed*, TSharedPtr<FPalmCrowdState>> ByPed;
    TArray<TWeakObjectPtr<APalmPed>> All;
    FRandomStream Rng = FRandomStream(20261119);
    uint32 Frame = 0;
    bool bFill = true;
    double FillBegan = 0., NextLog = 0., LastReal = 0.;
    float Quality = 1.f, FrameMs = 22.f, BudgetTimer = 3.f;
    int32 Target = 0;
    int32 Woken = 0, WokenInView = 0, WokenFarInView = 0, FillWoken = 0, FillInView = 0, Retired = 0, Turns = 0, Stood8 = 0, NoPoint = 0, ShutIn = 0;
    int32 Double = INDEX_NONE;
    int32 TwinRefused = 0, Refills = 0;
    FVector Origin = FVector::ZeroVector;
    bool bOriginLeft = false;
    bool bNearKnown = false;
    bool bRosterSeen = false;

    double SumFrame = 0., SumGame = 0., SumGpu = 0., MaxFrame = 0.;
    int32 CostFrames = 0, Over60 = 0;
    float LineFrame = 0.f, LineGame = 0.f, LineGpu = 0.f, LineMax = 0.f;
    int32 LineOver60 = 0;
    float StillMax = 0.f, StillMaxEver = 0.f;
    FVector Near = FVector::ZeroVector;
    FView View, Turned;
    bool bLens = false;
    FVector Lens = FVector::ZeroVector;
    int32 RoomMade = 0;
    int32 StartTurns = 0;
    int32 HeldTurns = 0, HeldStops = 0, HeldRefused = 0;
    int32 HeldJoined = 0;
    int32 TwinRetired = 0, TwinTurns = 0;

    float WallMs = 30.f, Cap = -1.f, FastFor = 0.f;
    int32 GovSteps = 0, LastTarget = -1;
    FVector HeroVelocity = FVector::ZeroVector;

    struct FTrail { double T = 0.; FVector P = FVector::ZeroVector; };
    TArray<FTrail> Trail;
    bool bCar = false;
    bool bInCar = false;
    FVector CarAt = FVector::ZeroVector, CarDir = FVector::ForwardVector, CarFwd = FVector::ForwardVector;
    float CarSpeed = 0.f, CarHalfL = 230.f, CarHalfW = 100.f;
    int32 CarDodges = 0, CarAside = 0, CarTight = 0, CarWakeRefused = 0, RoadSteps = 0, RoadTurns = 0, OnRoad = 0, WakeRoad = 0;
    int32 BandAway = 0, BandAlong = 0;
    int32 BandCut = 0, BandOther = 0, CarStay = 0;
    int32 SightRefused = 0, SightKept = 0;
    FVector Pace = FVector::ZeroVector;
    float FrameDt = .033f;
};
FRing GRing;

float KeepDist(const FRing& R, const FVector& From, const FVector& To)
{
    const FVector A(R.Near.X, R.Near.Y, 0.);
    const FVector B = R.bLens ? FVector(R.View.Loc.X, R.View.Loc.Y, 0.) : A;
    FVector OnWay, OnLine;
    FMath::SegmentDistToSegmentSafe(FVector(From.X, From.Y, 0.), FVector(To.X, To.Y, 0.), A, B, OnWay, OnLine);
    return float(FVector::Dist(OnWay, OnLine));
}

bool SeesBody(const UWorld* World, const FView& V, const FVector& Centre)
{
    if (!InView(V, Centre, 60000.f)) return false;
    const FCollisionQueryParams Params(SCENE_QUERY_STAT(PalmCrowdSight5), false);
    const FCollisionObjectQueryParams Level(ECC_WorldStatic);
    const FVector Side = FVector(-(Centre.Y - V.Loc.Y), Centre.X - V.Loc.X, 0.).GetSafeNormal() * 35.;
    const FVector Ends[5] = { Centre + FVector(0, 0, 70), Centre + FVector(0, 0, -20), Centre + FVector(0, 0, -80), Centre + Side + FVector(0, 0, 40), Centre - Side + FVector(0, 0, 40) };
    for (const FVector& End : Ends) if (!World->LineTraceTestByObjectType(V.Loc, End, Level, Params)) return true;
    return false;
}

bool SeenSoon(const UWorld* World, const FRing& R, const FVector& Centre, bool bAhead)
{
    if (SeesBody(World, R.View, Centre) || SeesBody(World, R.Turned, Centre)) return true;
    if (R.Pace.SizeSquared2D() < FMath::Square(50.)) return false;
    const float Times[4] = { R.FrameDt, .25f, .5f, 1.f };
    const int32 N = bAhead ? 4 : 1;
    for (int32 I = 0; I < N; ++I)
    {
        FView V = R.View; V.Loc = R.View.Loc + R.Pace * Times[I];
        if (SeesBody(World, V, Centre)) return true;
        FView W = R.Turned; W.Loc = V.Loc;
        if (SeesBody(World, W, Centre)) return true;
    }
    return false;
}

bool SeesNow(const UWorld* World, FRing& R, const FVector& Centre)
{
    const bool bOld = Sees(World, R.View, Centre);
    if (!GSight || bOld) return bOld;
    if (SeenSoon(World, R, Centre, false)) { ++R.SightKept; return true; }
    return false;
}

struct FSpawn { FVector Place = FVector::ZeroVector; int32 Lane = INDEX_NONE; float Dir = 1.f, Side = 60.f; bool bSeen = false; };

bool FindSpawn(const UWorld* World, FRing& R, const FVector& Focus, float MinHidden, float MinSeen, FSpawn& Out)
{
    TArray<float, TInlineAllocator<96>> Weights;
    float Total = 0.f;
    for (const FLane& L : GLanes) { const float W = LaneWeight(L, Focus, GSpawnFar); Weights.Add(W); Total += W; }
    if (Total <= 0.f) return false;
    const FCollisionQueryParams Params(SCENE_QUERY_STAT(PalmCrowdSpawn), false);
    for (int32 Try = 0; Try < 6; ++Try)
    {
        float X = R.Rng.FRand() * Total;
        int32 Pick = GLanes.Num() - 1;
        for (int32 I = 0; I < GLanes.Num(); ++I) { X -= Weights[I]; if (X <= 0.f && Weights[I] > 0.f) { Pick = I; break; } }
        const FLane& L = GLanes[Pick];
        const float Fa = L.AlongOf(Focus);
        const float A0 = FMath::Max(L.U0, Fa - GSpawnFar), A1 = FMath::Min(L.U1, Fa + GSpawnFar);
        if (A1 <= A0) continue;
        const float U = R.Rng.FRandRange(A0, A1);
        const float Dir = R.Rng.FRand() < .5f ? 1.f : -1.f;
        const float Side = FMath::Max(38.f, L.Half * R.Rng.FRandRange(.5f, 1.f));
        const FVector2D G = L.Point(U, L.Line(Dir, Side));
        if (FVector2D::DistSquared(G, FVector2D(Focus.X, Focus.Y)) > FMath::Square(GSpawnFar)) continue;
        const float FromPlayer = FVector2D::Distance(G, FVector2D(R.Near.X, R.Near.Y));
        if (FromPlayer < MinHidden) continue;

        const float Expect = PHPedMap::GroundY(float(G.Y) * .01f, float(G.X) * .01f) * 100.f;
        FHitResult Floor;
        if (!World->LineTraceSingleByObjectType(Floor, FVector(G.X, G.Y, Expect + 200.f), FVector(G.X, G.Y, Expect - 200.f),
            FCollisionObjectQueryParams(ECC_WorldStatic), Params)) continue;
        if (Floor.ImpactPoint.Z > Expect + 45.f || Floor.ImpactPoint.Z < Expect - 80.f) continue;
        if (GCarRule)
        {

            const float Mx = float(G.Y) * .01f, Mz = float(G.X) * .01f;
            if (PHPedMap::IsCarriageway(Mx, Mz) || (PHPedMap::OnStreetGrid(Mx, Mz) && Floor.ImpactPoint.Z < Expect - 8.f)) { ++R.WakeRoad; continue; }

            if (R.bCar)
            {
                const FVector Rel(G.X - R.CarAt.X, G.Y - R.CarAt.Y, 0.);
                const float Ahead = float(FVector::DotProduct(Rel, R.CarDir));
                const float Lat = float(FVector::DotProduct(Rel, FVector(-R.CarDir.Y, R.CarDir.X, 0.)));
                if (Ahead > -600.f && Ahead < R.CarSpeed * 3.f + 1500.f && FMath::Abs(Lat) < 450.f) { ++R.CarWakeRefused; continue; }
            }
        }
        const FVector Place(G.X, G.Y, Floor.ImpactPoint.Z + 94.f);

        if (World->OverlapBlockingTestByChannel(Place + FVector(0, 0, 4), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(36.f, 92.f), Params)) continue;
        bool bCrowded = false;
        for (const TWeakObjectPtr<APalmPed>& Other : R.All)
            if (const APalmPed* Ped = Other.Get())
                if (!Ped->IsHidden() && FVector::DistSquared2D(Ped->GetActorLocation(), Place) < FMath::Square(kApart)) { bCrowded = true; break; }
        if (bCrowded) continue;
        bool bSeen = Sees(World, R.View, Place) || Sees(World, R.Turned, Place);
        if (GSight && !bSeen && SeenSoon(World, R, Place, true)) { bSeen = true; ++R.SightRefused; }
        if (bSeen && (MinSeen < 0.f || FromPlayer < MinSeen)) continue;
        Out.Place = Place; Out.Lane = Pick; Out.Dir = Dir; Out.Side = Side; Out.bSeen = bSeen;
        return true;
    }
    return false;
}

void PutAway(FRing& R, FPalmCrowdState& S, double Now)
{
    if (APalmPed* Ped = S.Ped.Get()) { GOrder = FOrder(); GOrder.Kind = EOrder::PutAway; FPalmCrowdPort::NextStop(*Ped); }
    S.AwaySince = Now;
}

void Counts(const FRing& R, const UWorld* World, int32& Awake, int32& Away, int32& People, int32& Near15, int32& Near30, int32& InView60)
{
    Awake = Away = People = Near15 = Near30 = InView60 = 0;
    for (const TSharedPtr<FPalmCrowdState>& S : R.Residents) if (S->Ped.IsValid()) { if (S->bAway) ++Away; else ++Awake; }
    for (const TWeakObjectPtr<APalmPed>& Each : R.All)
    {
        const APalmPed* Ped = Each.Get();
        if (!Ped || Ped->IsHidden()) continue;
        ++People;
        const FVector C = Ped->GetActorLocation();
        const float D = FVector::Dist2D(C, R.Near);
        if (D < 1500.f) ++Near15;
        if (D < 3000.f) ++Near30;
        if (D < 6000.f && World && Sees(World, R.View, C)) ++InView60;
    }
}

FString Line(const FRing& R, const UWorld* World)
{
    int32 Awake, Away, People, Near15, Near30, InView60;
    Counts(R, World, Awake, Away, People, Near15, Near30, InView60);
    int32 Blocks = 0, Held = 0;
    for (const FLane& L : GLanes) Blocks += L.Blocks.Num();
    for (const TSharedPtr<FPalmCrowdState>& S : R.Residents) if (S->bHeld) ++Held;
    return FString::Printf(TEXT("awake=%d near15=%d near30=%d inview60=%d woken_in_view=%d away=%d people=%d target=%d ring=%d lanes=%d q=%.2f cost_ms=%.1f fill=%d fill_woken=%d fill_in_view=%d woken=%d woken_far_in_view=%d retired=%d turns=%d stood8=%d still_max=%.1f still_max_ever=%.1f no_point=%d shut_in=%d blocks=%d double_away=%d twin_refused=%d refills=%d room=%d extra=%d held=%d held_turns=%d held_stops=%d held_refused=%d start_turns=%d start_clear=%.0f frame_ms=%.1f game_ms=%.1f gpu_ms=%.1f frame_max_ms=%.0f over60=%d far=%.0f gone=%.0f bonus=%.0f seen_from=%.0f held_joined=%d twin_retired=%d twin_turns=%d wall_ms=%.1f cap=%.0f gov_steps=%d car=%d in_car=%d car_kmh=%.0f car_dodges=%d car_aside=%d car_tight=%d car_wake_refused=%d road_steps=%d road_turns=%d on_road=%d wake_road=%d band_cut=%d band_other=%d band_away=%d band_along=%d car_stay=%d sight=%d sight_refused=%d sight_kept=%d lane_end=%d"),
        Awake, Near15, Near30, InView60, R.WokenInView, Away, People, R.Target, R.Residents.Num(), GLanes.Num(), R.Quality, R.FrameMs,
        R.bFill ? 1 : 0, R.FillWoken, R.FillInView, R.Woken, R.WokenFarInView, R.Retired, R.Turns, R.Stood8, R.StillMax, R.StillMaxEver, R.NoPoint,
        R.ShutIn, Blocks, R.Double, R.TwinRefused, R.Refills, R.RoomMade, GExtras.Num(), Held, R.HeldTurns, R.HeldStops, R.HeldRefused, R.StartTurns, GStartClear, R.LineFrame, R.LineGame, R.LineGpu, R.LineMax, R.LineOver60,
        GSpawnFar, GDespawnFar, GZoneBonus, GSeenFrom, R.HeldJoined, R.TwinRetired, R.TwinTurns, R.WallMs, FMath::Max(0.f, R.Cap), R.GovSteps,
        GCarRule ? 1 : 0, R.bCar ? 1 : 0, R.bCar ? R.CarSpeed * .036f : 0.f, R.CarDodges, R.CarAside, R.CarTight, R.CarWakeRefused, R.RoadSteps, R.RoadTurns, R.OnRoad, R.WakeRoad,
        R.BandCut, R.BandOther, R.BandAway, R.BandAlong, R.CarStay, GSight ? 1 : 0, R.SightRefused, R.SightKept, GLaneEnd ? 1 : 0);
}
}

namespace
{

void StartOnly(UWorld* World, const TArray<TObjectPtr<APalmPed>>& People, float StartValue)
{
    if (!World) return;
    FRing& R = GRing;
    if (R.World.Get() != World) { GRing = FRing(); GOrder = FOrder(); R.World = World; GStartOnly = false; }
    const double Now = World->GetTimeSeconds();
    const APlayerController* PC = World->GetFirstPlayerController();
    const APawn* Pawn = PC ? PC->GetPawn().Get() : nullptr;
    if (!Pawn) return;
    GStartClear = StartValue >= 50.f ? FMath::Min(StartValue, 600.f) : 200.f;
    if (!GStartOnly)
    {
        GStartOnly = true;
        UE_LOG(LogPalmPeople, Display, TEXT("PALM_PEOPLE start_rule=on ring=off clear=%.0f until_m=%.0f t=%.1f"), GStartClear, kHeldUntil * .01f, Now);
    }
    R.View = ReadView(PC);
    const FVector Here = Pawn->GetActorLocation();
    if (!R.bNearKnown) { R.bNearKnown = true; R.Origin = Here; R.Near = Here; }
    const bool bJumped = FVector::DistSquared2D(Here, R.Near) > FMath::Square(kJump);
    R.Near = Here;
    R.bLens = R.View.bValid && FVector::DistSquared2D(R.View.Loc, R.Near) < FMath::Square(800.f);
    if (R.bLens) R.Lens = R.View.Loc + R.View.Rot.Vector().GetSafeNormal2D() * 100.;
    if (bJumped || StartValue < 1.f || FVector::DistSquared2D(Here, R.Origin) > FMath::Square(kHeldUntil))
    {
        int32 Held = 0;
        for (const TSharedPtr<FPalmCrowdState>& S : R.Residents)
            if (APalmPed* Ped = S->Ped.Get()) { GOrder = FOrder(); GOrder.Kind = EOrder::Release; FPalmCrowdPort::NextStop(*Ped); ++Held; }
        UE_LOG(LogPalmPeople, Display, TEXT("PALM_PEOPLE start_rule=done released=%d held_turns=%d held_stops=%d moved_m=%.0f t=%.1f"), Held, R.HeldTurns, R.HeldStops,
            FVector::Dist2D(Here, R.Origin) * .01f, Now);
        GRing = FRing(); GOrder = FOrder(); GStartOnly = false; GStartDone = true;
        return;
    }

    for (APalmPed* Ped : People)
    {
        if (!IsValid(Ped) || Ped->GetRole() != EPalmRole::Resident || R.ByPed.Contains(Ped)) continue;
        if (FVector::DistSquared2D(Ped->GetActorLocation(), R.Origin) > FMath::Square(kHeldUntil)) continue;
        TSharedPtr<FPalmCrowdState> S = MakeShared<FPalmCrowdState>();
        S->Ped = Ped; S->Preset = Ped->GetRosterIndex(); S->bHeld = true; S->bStart = true;
        GOrder = FOrder(); GOrder.Kind = EOrder::Enrol; GOrder.State = S;
        FPalmCrowdPort::NextStop(*Ped);
        R.Residents.Add(S); R.ByPed.Add(Ped, S);
    }
    static const IConsoleVariable* const Room = IConsoleManager::Get().FindConsoleVariable(TEXT("palm.Life.Room"));
    const bool bLetsGo = Room && Room->GetInt() != 0;
    for (const TSharedPtr<FPalmCrowdState>& S : R.Residents)
    {
        APalmPed* Ped = S->Ped.Get();
        if (!Ped || !S->bHeld || Now < S->NextRoom) continue;
        S->NextRoom = Now + .2;
        // Between the player and his parked car this rule held a woman up for as long as he stood there. Who has stood beside him for three seconds is free of it, and passes him as everybody does later on.
        const FVector At = Ped->GetActorLocation();
        if (FVector::DistSquared2D(At, S->StillRef) > FMath::Square(40.)) { S->StillRef = At; S->StillSince = Now; }
        else if (bLetsGo && Now - S->StillSince > 3. && KeepDist(R, At, At) < GStartClear + 60.f)
        {
            GOrder = FOrder(); GOrder.Kind = EOrder::Release;
            FPalmCrowdPort::NextStop(*Ped);
            S->bHeld = false;
            UE_LOG(LogPalmPeople, Display, TEXT("PALM_PEOPLE start_rule lets %d go at=(%.0f,%.0f) t=%.1f"), S->Preset, At.X, At.Y, Now);
            continue;
        }
        GOrder = FOrder(); GOrder.Kind = EOrder::Clear;
        FPalmCrowdPort::NextStop(*Ped);
    }
}
}

bool FPalmCrowdPort::NextStop(APalmPed& P)
{
    if (!GLive && !GStartOnly) return false;
    const FOrder Order = GOrder;
    GOrder = FOrder();
    FPalmCrowdState* S = P.CrowdPort.Get();
    UCharacterMovementComponent* Move = P.GetCharacterMovement();
    auto Rouse = [&P, Move]()
    {
        P.SetActorHiddenInGame(false);
        P.SetActorEnableCollision(true);
        Move->SetMovementMode(MOVE_Walking);
        P.GetMesh()->SetComponentTickEnabled(true);
        if (P.Outfit) P.Outfit->SetComponentTickEnabled(true);
        P.SetActorTickEnabled(true);
    };
    switch (Order.Kind)
    {
    case EOrder::Enrol:
        if (Order.State.IsValid())
        {
            P.CrowdPort = Order.State;
            Order.State->Home0 = P.Home;
            Order.State->Along0 = P.Along;
        }
        return true;
    case EOrder::PutAway:
        if (S && !S->bAway)
        {
            P.ConsumeMovementInputVector();
            Move->StopMovementImmediately();
            Move->DisableMovement();
            P.SetActorTickEnabled(false);
            P.GetMesh()->SetComponentTickEnabled(false);
            if (P.Outfit) P.Outfit->SetComponentTickEnabled(false);
            P.SetActorEnableCollision(false);
            P.SetActorHiddenInGame(true);
            S->bAway = true; S->bPlain = true; S->bWalking = false; S->bWaypoint = false;
        }
        return true;
    case EOrder::Restore:
        if (S && S->bExtra)
        {

            if (!S->bAway)
            {
                P.ConsumeMovementInputVector();
                Move->StopMovementImmediately();
                Move->DisableMovement();
                P.SetActorTickEnabled(false);
                P.GetMesh()->SetComponentTickEnabled(false);
                if (P.Outfit) P.Outfit->SetComponentTickEnabled(false);
                P.SetActorEnableCollision(false);
                P.SetActorHiddenInGame(true);
            }
            P.CrowdPort.Reset();
        }
        else if (S)
        {

            P.SetActorLocationAndRotation(S->Home0, S->Along0.Rotation(), false, nullptr, ETeleportType::TeleportPhysics);
            if (S->bAway) Rouse();
            P.Home = S->Home0; P.LastPosition = S->Home0; P.Along = S->Along0;
            P.Leg = 0; P.Phase = 0.f; P.FleeLeft = 0.f; P.bFollowing = false;
            P.CrowdPort.Reset();
            P.NextStop();
        }
        return true;
    case EOrder::Wake:
        if (!S || !GLanes.IsValidIndex(Order.Lane)) return true;
        {
            S->Lane = Order.Lane; S->Dir = Order.Dir; S->Side = Order.Side; S->Side0 = Order.Side; S->bMoved = false;
            const FVector Heading = GLanes[Order.Lane].Heading(Order.Dir);
            P.SetActorLocationAndRotation(Order.Place, Heading.Rotation(), false, nullptr, ETeleportType::TeleportPhysics);
            if (S->bAway) Rouse();
            S->bAway = false; S->bPlain = true; S->bWalking = false; S->bCounted8 = false; S->bHeld = false;
            S->ThoughtAt = P.GetWorld()->GetTimeSeconds();
            S->Slack = GPlanRng.FRandRange(0.f, FMath::Min(900.f, (GLanes[Order.Lane].U1 - GLanes[Order.Lane].U0) * .3f));
            P.Home = Order.Place; P.LastPosition = Order.Place;
            P.FleeLeft = 0.f; P.Contact = 0.f; P.bFollowing = false; P.bChasing = false;
            P.ThinkTimer = .03f * (P.Index % 13);
        }
        break;
    case EOrder::Turn:
        if (!S || S->bAway) return true;
        if (GLanes.IsValidIndex(S->Lane))
        {

            FLane& Lane = GLanes[S->Lane];
            const FVector At = P.GetActorLocation();
            const FCollisionObjectQueryParams Pawns(ECC_Pawn);
            FCollisionQueryParams Params(SCENE_QUERY_STAT(PalmCrowdWay), false, &P);
            TArray<FOverlapResult> Found;
            P.GetWorld()->OverlapMultiByObjectType(Found, At + Lane.Heading(S->Dir) * 110.f, FQuat::Identity, Pawns, FCollisionShape::MakeSphere(120.f), Params);
            bool bSomebody = false;
            for (const FOverlapResult& Each : Found)
            {
                const AActor* Actor = Each.GetActor();
                if (const APalmPed* Other = Cast<APalmPed>(Actor))
                {
                    const EPalmRole Kind = Other->GetRole();
                    if (Other->IsAvailable() && Kind != EPalmRole::Vendor && Kind != EPalmRole::Lifeguard && Kind != EPalmRole::Musician) { bSomebody = true; break; }
                }
                else if (Cast<ACharacter>(Actor)) { bSomebody = true; break; }
            }
            const double Now = P.GetWorld()->GetTimeSeconds();
            Lane.Blocks.RemoveAll([Now](const FLane::FBlock& B) { return B.Until <= Now; });
            if (!bSomebody && Lane.Blocks.Num() < 12)
            {
                FLane::FBlock Block;
                Block.U = Lane.AlongOf(At) + S->Dir * 60.f; Block.Dir = S->Dir; Block.Until = Now + 1800.;

                if (!GLaneEnd || (Block.U > Lane.U0 + 150.f && Block.U < Lane.U1 - 150.f && OnBand(Lane, At))) Lane.Blocks.Add(Block);
            }
        }
        S->Dir = -S->Dir;
        break;
    case EOrder::Advance:
        if (!S || S->bAway) return true;
        break;
    case EOrder::Clear:
        if (!S || S->bAway || !S->bHeld) return true;
        break;
    case EOrder::Dodge:

        if (!S || S->bAway || !P.IsAvailable() || P.bChasing) return true;
        {
            const double Now = P.GetWorld()->GetTimeSeconds();
            if (P.FleeLeft > 0.f && Now >= S->DodgeUntil) return true;
            const FVector Here = P.GetActorLocation();
            P.ReplyState = APalmPed::EReplyState::None;
            P.bFollowing = false;
            P.Goal = FVector(Order.Place.X, Order.Place.Y, Here.Z);
            P.Phase = 0.f;
            P.FleeLeft = FMath::Max(Order.Rest, .4f);
            Move->MaxWalkSpeed = 430.f * UPalmMotionLibrary::ActivePlan().SprintSpeed / 690.f;
            S->Planned = P.Goal; S->bPlain = false; S->bWalking = false; S->bWaypoint = false;
            if (!S->bHeld && GLanes.IsValidIndex(S->Lane))
            {

                const FLane& L = GLanes[S->Lane];
                S->Side = FMath::Clamp(L.AcrossOf(Order.Stay), -200.f, 200.f) * (L.bNorth ? S->Dir : -S->Dir);
                S->bMoved = true; S->RoomUntil = Now + 6.;
            }
        }
        return true;
    case EOrder::Release:

        P.CrowdPort.Reset();
        return true;
    default:
        break;
    }
    if (S && S->bHeld && !S->bAway && GRing.bNearKnown && (Order.Kind == EOrder::None || Order.Kind == EOrder::Clear))
    {

        const FVector Here = P.GetActorLocation();
        const float Own = KeepDist(GRing, Here, Here);

        auto Clear = [&](const FVector& To) { return KeepDist(GRing, Here, To) >= FMath::Min(GStartClear, Own - 5.f); };
        bool bJoin = false;
        if (Order.Kind == EOrder::Clear)
        {

            const bool bOwnWill = P.IsAvailable() && !P.bChasing && !P.bFollowing && P.FleeLeft <= 0.f && P.ReplyState == APalmPed::EReplyState::None;
            if (Order.bJoin)
            {
                if (!bOwnWill || !GLive || GLanes.IsEmpty()) return true;
                bJoin = true;
            }
            else
            {
                const FVector Way(P.Goal.X - Here.X, P.Goal.Y - Here.Y, 0.);
                const float Len = float(Way.Size());
                if (!bOwnWill || P.Phase > 0.f || Len < 85.f || Clear(Here + Way * (FMath::Min(Len, 150.f) / Len))) return true;
                P.Goal = Here; P.Phase = .5f;
                ++GRing.HeldStops;
                return true;
            }
        }
        const float Extent = 680.f + (P.Index % 5) * 73.f;

        auto Reach = [&](const FVector& End, FVector& Out)
        {
            for (int32 K = 6; K >= 1; --K)
            {
                const FVector To = Here + (End - Here) * (K / 6.f);
                if (K < 6 && FVector::DistSquared2D(Here, To) < FMath::Square(250.f)) break;
                if (Clear(To)) { Out = To; return true; }
            }
            return false;
        };
        P.ReplyState = APalmPed::EReplyState::None;
        ++P.Leg;
        const float Sign = P.Leg % 2 == 0 ? -1.f : 1.f;
        FVector Goal = P.Home + P.Along * Extent * Sign;
        float Pause = 1.2f + .36f * (P.Index % 7);
        if (!bJoin && !Clear(Goal))
        {
            ++GRing.HeldTurns;
            FVector Free = Here;
            if (Reach(Goal, Free)) Goal = Free;
            else if (Reach(P.Home - P.Along * Extent * Sign, Free)) { ++P.Leg; Goal = Free; }
            else if (GLive) bJoin = !GLanes.IsEmpty();
            else
            {

                const FVector Further = Here + P.Along * (FVector::DotProduct(Here - GRing.Near, P.Along) >= 0. ? 400.f : -400.f);
                Goal = Clear(Further) ? Further : Here;
            }
            if (!bJoin) Pause = Goal.Equals(Here, 1.f) ? 2.f : FMath::Min(Pause, .4f);
        }
        if (!bJoin)
        {
            P.Goal = Goal;
            P.Phase = Pause;
            Move->MaxWalkSpeed = (135.f + (P.Index % 6) * 5.f) * UPalmMotionLibrary::ActivePlan().PedestrianPace;
            return true;
        }

        S->bHeld = false;
        S->Lane = NearestLane(Here);
        S->Dir = GLanes[S->Lane].AlongOf(Here) >= GLanes[S->Lane].AlongOf(GRing.Near) ? 1.f : -1.f;
        S->Side = FMath::Max(38.f, GLanes[S->Lane].Half * .75f); S->Side0 = S->Side; S->bMoved = false;
        S->Slack = GPlanRng.FRandRange(0.f, FMath::Min(900.f, (GLanes[S->Lane].U1 - GLanes[S->Lane].U0) * .3f));
        S->bPlain = true; S->bWalking = false; S->bWaypoint = false; S->bCounted8 = false;
        S->ThoughtAt = S->StillSince = S->WaySince = S->HiddenSince = S->PlaceSince = P.GetWorld()->GetTimeSeconds();
        S->StillRef = S->PlaceRef = Here; S->WayRef = GLanes[S->Lane].AlongOf(Here);
        ++GRing.HeldJoined;
    }
    if (!S || S->bAway || S->bHeld || GLanes.IsEmpty()) return false;

    const FVector Here = P.GetActorLocation();
    if (!GLanes.IsValidIndex(S->Lane) || OffLane(GLanes[S->Lane], Here)) S->Lane = NearestLane(Here);
    const FLane& L = GLanes[S->Lane];
    const float U = L.AlongOf(Here);
    const double Now = P.GetWorld()->GetTimeSeconds();

    auto EndOf = [&L, U, Now, S](float Dir)
    {
        float End = Dir > 0.f ? L.U1 - S->Slack : L.U0 + S->Slack;
        for (const FLane::FBlock& B : L.Blocks)
            if (B.Until > Now && B.Dir == Dir && (B.U - U) * Dir > 0.f) End = Dir > 0.f ? FMath::Min(End, B.U - 250.f) : FMath::Max(End, B.U + 250.f);
        return GLaneEnd ? FMath::Clamp(End, L.U0, L.U1) : End;
    };
    if (Order.bBack) S->Dir = -S->Dir;
    float End = EndOf(S->Dir);
    float Pause = Order.Rest;
    if ((End - U) * S->Dir < (Order.bArrive ? 330.f : 150.f))
    {

        S->Dir = -S->Dir;
        S->Slack = GPlanRng.FRandRange(0.f, FMath::Min(900.f, (L.U1 - L.U0) * .3f));
        End = EndOf(S->Dir);
        if (Order.Kind == EOrder::None || Order.bArrive) Pause = .6f + .25f * (P.Index % 5);

        if (GLaneEndFull && (End - U) * S->Dir < 300.f) End = S->Dir > 0.f ? L.U1 : L.U0;
    }

    if (Order.Kind == EOrder::None && !P.Goal.Equals(S->Planned, 1.f))
    {
        const float Across = FMath::Clamp(L.AcrossOf(Here), -L.Half, L.Half);
        S->Side = Across * (L.bNorth ? S->Dir : -S->Dir);
    }
    if (Order.bHome) { S->Side = S->Side0; S->bMoved = false; S->RoomUntil = Now + 6.; }
    else if (Order.bShift) { S->Side = FMath::Clamp(Order.Side, -200.f, 200.f) * (L.bNorth ? S->Dir : -S->Dir); S->RoomUntil = Now + 6.; S->bMoved = true; }
    const float V = L.Line(S->Dir, S->Side);
    const float Off = FMath::Abs(L.AcrossOf(Here) - V);
    float Step = FMath::Abs(End - U);
    bool bWay = false;
    if (L.bCurve && Step > 3000.f) { Step = 3000.f; bWay = true; }

    const bool bRoom = Order.bShift || Order.bHome || Now < S->RoomUntil;
    if (Off > (bRoom ? 15.f : 60.f))
    {

        const float Merge = bRoom ? FMath::Clamp(Off * 2.5f, 200.f, 600.f) : FMath::Clamp(Off * 4.f, 400.f, 1200.f);
        if (Step > Merge) { Step = Merge; bWay = true; }
    }

    const float GoalU = GLaneEnd ? FMath::Clamp(U + S->Dir * Step, L.U0, L.U1) : U + S->Dir * Step;
    const FVector2D G = L.Point(GoalU, V);
    P.ReplyState = APalmPed::EReplyState::None;
    P.Leg = 1;
    P.Along = L.Heading(S->Dir);
    P.Goal = FVector(G.X, G.Y, Here.Z);
    P.Phase = Pause;
    if (Move->IsMovingOnGround()) P.Home = Here;

    Move->MaxWalkSpeed = (135.f + (P.Index % 6) * 5.f) * UPalmMotionLibrary::ActivePlan().PedestrianPace;
    if (Order.Kind == EOrder::Wake) Move->Velocity = P.Along * Move->MaxWalkSpeed;
    S->Planned = P.Goal;
    S->bWaypoint = bWay;
    return true;
}

void FPalmCrowdPort::Detail(APalmPed& P, float DistanceCm)
{
    if (!GLive) return;
    FPalmCrowdState* S = P.CrowdPort.Get();
    if (!S || S->bAway || S->bHeld) return;
    S->ThoughtAt = P.GetWorld()->GetTimeSeconds();

    S->bPlain = P.IsAvailable() && !P.bChasing && !P.bFollowing && P.FleeLeft <= 0.f && P.ReplyState == APalmPed::EReplyState::None;
    const float ToGoal = FVector::Dist2D(P.GetActorLocation(), P.Goal);
    S->bWalking = S->bPlain && P.Phase <= 0.f && ToGoal > 60.f;

    if (S->bWalking && S->bWaypoint && ToGoal < 400.f && P.Goal.Equals(S->Planned, 1.f))
    {
        GOrder = FOrder();
        GOrder.Kind = EOrder::Advance;
        NextStop(P);
    }

    else if (GCarRule && S->bPlain && P.Phase <= 0.f && GLanes.IsValidIndex(S->Lane) && !P.Goal.Equals(S->Planned, 1.f))
    {
        const FLane& L = GLanes[S->Lane];
        const FVector Here = P.GetActorLocation();
        if (!OnBand(L, P.Goal) && !OffLane(L, Here))
        {
            const FVector Along = L.Heading(S->Dir), Across(-Along.Y, Along.X, 0.);
            const FVector Way(P.Goal.X - Here.X, P.Goal.Y - Here.Y, 0.);
            const FVector Other = Here + Along * FVector::DotProduct(Way, Along) - Across * FVector::DotProduct(Way, Across);
            if (OnBand(L, Other)) { P.Goal = FVector(Other.X, Other.Y, P.Goal.Z); ++GRing.RoadSteps; }
            else
            {
                GOrder = FOrder(); GOrder.Kind = EOrder::Advance; GOrder.bBack = true; GOrder.Rest = .4f;
                NextStop(P);
                ++GRing.RoadTurns;
            }
        }
    }
}

bool FPalmCrowd::IsAway(const APalmPed* Ped)
{
    return GEverLive && Ped && Ped->IsHidden();
}

int32 FPalmCrowd::ExtraWanted()
{
    ReadStart();
    return GExtraWanted;
}

int32 FPalmCrowd::ExtraPreset(int32 K, int32 Total, int32 PlayerPreset)
{

    if (Total <= 0) return 0;
    int32 Preset = (K * 17 + 7) % Total;
    if (Preset == PlayerPreset) Preset = (Preset + 1) % Total;
    return Preset;
}

bool FPalmCrowd::NoHeroLook()
{
    ReadStart();
    return CVarPalmPeopleNoHeroLook.GetValueOnGameThread() != 0;
}

bool FPalmCrowd::NoRoadWay()
{
    ReadStart();
    return CVarPalmPeopleNoRoadWay.GetValueOnGameThread() != 0;
}

bool FPalmCrowd::SidewalkFor(const FVector& P, const FVector& Along, float Extent, FVector& OutHome, FVector& OutAlong, FString& OutLane)
{

    BuildLanes();
    int32 Best = INDEX_NONE; float BestScore = TNumericLimits<float>::Max(); FVector2D BestAt = FVector2D::ZeroVector;
    for (int32 I = 0; I < GLanes.Num(); ++I)
    {
        const FLane& L = GLanes[I];
        if (L.bCurve || L.U1 - L.U0 < 2.f * Extent + 100.f) continue;
        float U = FMath::Clamp(L.AlongOf(P), L.U0 + Extent + 50.f, L.U1 - Extent - 50.f);
        const float V = FMath::Clamp(L.AcrossOf(P), -L.Half, L.Half);

        if (CVarPalmPeopleNoRoadWay.GetValueOnGameThread() >= 2 && GWorld)
        {
            auto EndsOk = [&](float At)
            {
                for (const float E : { -Extent - 50.f, -Extent, Extent, Extent + 50.f })
                {
                    const FVector2D Q = L.Point(At + E, V);
                    if (!OwnFloor(GWorld, Q.X, Q.Y)) return false;
                }
                return true;
            };
            if (!EndsOk(U))
            {
                bool bFound = false;
                for (float D = 25.f; D <= 800.f && !bFound; D += 25.f)
                    for (const float Sign : { 1.f, -1.f })
                    {
                        const float T = U + Sign * D;
                        if (bFound || T < L.U0 + Extent + 50.f || T > L.U1 - Extent - 50.f) continue;
                        if (EndsOk(T)) { U = T; bFound = true; }
                    }
                if (!bFound) continue;
            }
        }
        const FVector2D C = L.Point(U, V);
        const float Far = FMath::Sqrt(FMath::Square(float(P.X) - float(C.X)) + FMath::Square(float(P.Y) - float(C.Y)));

        const float Score = Far + (1.f - FMath::Abs(float(FVector::DotProduct(Along.GetSafeNormal2D(), L.Heading(1.f))))) * 300.f;
        if (Score < BestScore) { BestScore = Score; Best = I; BestAt = C; }
    }
    if (Best == INDEX_NONE) return false;
    const FLane& L = GLanes[Best];
    OutHome = FVector(BestAt.X, BestAt.Y, P.Z);
    OutAlong = L.Heading(FVector::DotProduct(Along, L.Heading(1.f)) < 0. ? -1.f : 1.f);
    OutLane = FString(ANSI_TO_TCHAR(L.Name));
    return true;
}

void FPalmCrowd::Say(const FString& Line)
{
    UE_LOG(LogPalmPeople, Display, TEXT("%s"), *Line);
}

void FPalmCrowd::NoteExtra(const APalmPed* Ped)
{
    if (Ped) GExtras.Add(Ped);
}

void FPalmCrowd::Reset()
{
    GRing = FRing();
    GOrder = FOrder();
    GLive = false;
    GStartOnly = false;
    GStartDone = false;
    GEverLive = false;
    GExtras.Reset();
    GStartRead = false;
    if (GLanesTrimmed) { GLanes.Reset(); GLanesTrimmed = false; }
    for (FLane& L : GLanes) L.Blocks.Reset();
}

FString FPalmCrowd::Describe()
{
    if (!GLive)
    {
        int32 Held = 0;
        for (const TSharedPtr<FPalmCrowdState>& S : GRing.Residents) if (S->bHeld) ++Held;
        return FString::Printf(TEXT("live=0 variable=%d start_rule=%d start_done=%d held=%d held_turns=%d held_stops=%d start_clear=%.0f"), CVarPalmPeople.GetValueOnGameThread(),
            GStartOnly ? 1 : 0, GStartDone ? 1 : 0, GStartOnly ? Held : 0, GStartOnly ? GRing.HeldTurns : 0, GStartOnly ? GRing.HeldStops : 0, GStartOnly ? GStartClear : 0.f);
    }
    return FString::Printf(TEXT("live=1 variable=%d "), CVarPalmPeople.GetValueOnGameThread()) + Line(GRing, GRing.World.Get());
}

FString FPalmCrowd::Rows()
{
    FString Out;
    if (!GLive) return Out;
    const UWorld* World = GRing.World.Get();
    const double Now = World ? World->GetTimeSeconds() : 0.;
    for (const TSharedPtr<FPalmCrowdState>& S : GRing.Residents)
    {
        const APalmPed* Ped = S->Ped.Get();
        if (!Ped) continue;
        const FVector C = Ped->GetActorLocation();
        Out += FString::Printf(TEXT("%d %d %d %d %.0f %.0f %.0f %.1f %d%d%d%d %.1f;"), S->Preset, S->bAway ? 1 : 0, S->Lane, S->Dir > 0.f ? 1 : -1, C.X, C.Y, C.Z,
            S->bAway || !S->bWalking ? 0.f : float(Now - S->StillSince), S->bHeld ? 1 : 0, S->bPlain ? 1 : 0, S->bWalking ? 1 : 0, S->bExtra ? 1 : 0, float(Now - S->ThoughtAt));
    }
    return Out;
}

void FPalmCrowd::Tick(UWorld* World, const TArray<TObjectPtr<APalmPed>>& People, AGulfCharacter* Hero, float DeltaSeconds, bool bRosterDone)
{
    ReadStart();
    const bool bWant = CVarPalmPeople.GetValueOnGameThread() != 0;
    const float StartValue = CVarPalmPeopleStartClear.GetValueOnGameThread();
    if (!bWant && !GLive)
    {

        if (GStartOnly || (StartValue >= 1.f && !GStartDone && !GEverLive)) StartOnly(World, People, StartValue);
        return;
    }
    if (!World) return;
    FRing& R = GRing;
    if (GStartOnly)
    {

        for (const TSharedPtr<FPalmCrowdState>& S : R.Residents)
            if (APalmPed* Ped = S->Ped.Get()) { GOrder = FOrder(); GOrder.Kind = EOrder::Release; FPalmCrowdPort::NextStop(*Ped); }
        GRing = FRing(); GOrder = FOrder(); GStartOnly = false; GStartDone = true;
    }
    if (R.World.Get() != World) { GRing = FRing(); GOrder = FOrder(); GLive = false; R.World = World; }
    const double Now = World->GetTimeSeconds();
    if (!bWant)
    {

        int32 Restored = 0;
        for (const TSharedPtr<FPalmCrowdState>& S : R.Residents)
            if (APalmPed* Ped = S->Ped.Get()) { GOrder = FOrder(); GOrder.Kind = EOrder::Restore; FPalmCrowdPort::NextStop(*Ped); ++Restored; }
        UE_LOG(LogPalmPeople, Display, TEXT("PALM_PEOPLE state=off restored=%d %s"), Restored, *Line(R, World));
        GRing = FRing(); GOrder = FOrder(); GLive = false;
        return;
    }
    if (!GLive)
    {
        GLive = true;
        GEverLive = true;
        BuildLanes();
        R.bFill = true; R.FillBegan = Now; R.NextLog = Now + 10.; R.LastReal = FPlatformTime::Seconds();
        UE_LOG(LogPalmPeople, Display, TEXT("PALM_PEOPLE state=on lanes=%d ring=%d budget_ms=%.0f t=%.1f"), GLanes.Num(),
            CVarPalmPeopleRing.GetValueOnGameThread(), CVarPalmPeopleBudget.GetValueOnGameThread(), Now);
    }
    ++R.Frame;
    GSpawnNear = FMath::Max(500.f, CVarPalmPeopleNear.GetValueOnGameThread());
    GSpawnFar = FMath::Max(GSpawnNear + 1000.f, CVarPalmPeopleFar.GetValueOnGameThread());
    GDespawnFar = FMath::Max(GSpawnFar + 500.f, CVarPalmPeopleGone.GetValueOnGameThread());
    GMidFar = FMath::Clamp(CVarPalmPeopleMid.GetValueOnGameThread(), GSpawnNear, GDespawnFar);
    GZoneBonus = FMath::Max(1.f, CVarPalmPeopleZoneBonus.GetValueOnGameThread());
    GZoneReach = FMath::Max(0.f, CVarPalmPeopleZoneReach.GetValueOnGameThread());
    GSeenFrom = FMath::Max(0.f, CVarPalmPeopleSeenFrom.GetValueOnGameThread());
    GStartClear = StartValue < 0.f ? 0.f : (StartValue >= 50.f ? FMath::Min(StartValue, 600.f) : 200.f);
    GCarRule = CVarPalmPeopleCar.GetValueOnGameThread() != 0;
    GCarBand = CVarPalmPeopleCar.GetValueOnGameThread() >= 2;
    GSight = CVarPalmPeopleSight.GetValueOnGameThread() != 0;
    GLaneEnd = CVarPalmPeopleLaneEnd.GetValueOnGameThread() != 0;
    GLaneEndFull = CVarPalmPeopleLaneEnd.GetValueOnGameThread() >= 2;
    const APlayerController* PC = World->GetFirstPlayerController();
    const APawn* Pawn = PC ? PC->GetPawn().Get() : nullptr;
    if (!Pawn) Pawn = Hero;
    if (!Pawn || GLanes.IsEmpty()) return;
    if (GLaneEnd && !GLanesTrimmed) TrimLanes(World);
    {
        const FView Before = R.View;
        R.View = ReadView(PC);
        R.Turned = TurnedOn(R.View, Before, DeltaSeconds);
    }
    {
        const FVector Here = Pawn->GetActorLocation();
        if (!R.bNearKnown) { R.bNearKnown = true; R.Origin = Here; }
        else if (FVector::DistSquared2D(Here, R.Near) > FMath::Square(kJump))
        {

            R.bFill = true; R.FillBegan = Now; ++R.Refills;
            for (const TSharedPtr<FPalmCrowdState>& S : R.Residents) S->NextCheck = Now;
            UE_LOG(LogPalmPeople, Display, TEXT("PALM_PEOPLE refill the player moved %.0f m in one frame t=%.1f"), FVector::Dist2D(Here, R.Near) * .01f, Now);
        }
        R.Near = Here;
        if (!R.bOriginLeft && FVector::DistSquared2D(Here, R.Origin) > FMath::Square(kHeldUntil))
        {

            R.bOriginLeft = true;
            for (const TSharedPtr<FPalmCrowdState>& S : R.Residents)
                if (S->bHeld)
                {
                    S->bHeld = false;
                    S->ThoughtAt = S->StillSince = S->WaySince = S->HiddenSince = Now;
                    if (APalmPed* Ped = S->Ped.Get()) { S->StillRef = Ped->GetActorLocation(); GOrder = FOrder(); GOrder.Kind = EOrder::Advance; FPalmCrowdPort::NextStop(*Ped); }
                }
        }
    }
    R.bLens = R.View.bValid && FVector::DistSquared2D(R.View.Loc, R.Near) < FMath::Square(800.f);
    if (R.bLens) R.Lens = R.View.Loc + R.View.Rot.Vector().GetSafeNormal2D() * 100.;

    R.bCar = false; R.bInCar = false;
    if (GCarRule && Hero && Pawn != Hero)
    {
        const FVector Here = R.Near;
        {
            R.bInCar = true; R.CarAt = Here; R.CarFwd = Pawn->GetActorForwardVector().GetSafeNormal2D();
            if (R.CarFwd.IsNearlyZero()) R.CarFwd = FVector::ForwardVector;
            const UBoxComponent* Box = Cast<UBoxComponent>(Pawn->GetRootComponent());
            const FVector Extent = Box ? Box->GetScaledBoxExtent() : FVector(230., 100., 70.);
            R.CarHalfL = FMath::Clamp(float(Extent.X), 100.f, 700.f); R.CarHalfW = FMath::Clamp(float(Extent.Y), 40.f, 220.f);
        }
        if (R.Trail.Num() > 0 && FVector::DistSquared2D(Here, R.Trail.Last().P) > FMath::Square(kJump)) R.Trail.Reset();
        if (R.Trail.Num() == 0 || Now - R.Trail.Last().T >= .03) { FRing::FTrail Sample; Sample.T = Now; Sample.P = Here; R.Trail.Add(Sample); }
        while (R.Trail.Num() > 2 && Now - R.Trail[1].T >= .25) R.Trail.RemoveAt(0);
        const double Span = Now - R.Trail[0].T;
        if (Span > .02)
        {
            const FVector Pace((Here.X - R.Trail[0].P.X) / Span, (Here.Y - R.Trail[0].P.Y) / Span, 0.);
            const float Speed = float(Pace.Size());
            if (Speed > kCarSlow && Speed < 9000.f)
            {
                R.bCar = true; R.CarSpeed = Speed; R.CarDir = Pace / Speed;
            }
        }
    }
    else R.Trail.Reset();

    FVector Focus = R.Near;
    const FVector Velocity = Pawn->GetVelocity();
    R.HeroVelocity = FVector(Velocity.X, Velocity.Y, 0.);
    R.Pace = R.bInCar ? (R.bCar ? R.CarDir * R.CarSpeed : FVector::ZeroVector) : R.HeroVelocity;
    R.FrameDt = FMath::Clamp(DeltaSeconds, .005f, .25f);
    if (Velocity.SizeSquared2D() > FMath::Square(800.f)) Focus += FVector(Velocity.X, Velocity.Y, 0.).GetClampedToMaxSize(2500.) * 2.;

    R.Double = (CVarPalmPeopleDouble.GetValueOnGameThread() == 0 && Hero) ? Hero->GetPresetIndex() : INDEX_NONE;

    R.All.Reset(People.Num());
    for (APalmPed* Ped : People) if (IsValid(Ped)) R.All.Add(Ped);

    for (APalmPed* Ped : People)
    {
        if (!IsValid(Ped) || Ped->GetRole() != EPalmRole::Resident || R.ByPed.Contains(Ped)) continue;
        TSharedPtr<FPalmCrowdState> S = MakeShared<FPalmCrowdState>();
        S->Ped = Ped; S->Preset = Ped->GetRosterIndex();
        S->bExtra = GExtras.Contains(Ped);
        S->StillSince = S->WaySince = S->HiddenSince = S->ThoughtAt = Now;
        GOrder = FOrder(); GOrder.Kind = EOrder::Enrol; GOrder.State = S;
        FPalmCrowdPort::NextStop(*Ped);
        R.Residents.Add(S); R.ByPed.Add(Ped, S);

        const FVector C = Ped->GetActorLocation();

        const bool bStart = !bRosterDone && !S->bExtra && !R.bOriginLeft && S->Preset != R.Double && FVector::DistSquared2D(C, R.Origin) < FMath::Square(kHeldUntil);
        const bool bInKeep = bStart && KeepDist(R, C, C) < GStartClear;
        if (bInKeep) ++R.HeldRefused;
        if (bStart && !bInKeep) { S->bHeld = true; S->bStart = true; }
        else if (!bRosterDone || FVector::DistSquared2D(C, R.Near) > FMath::Square(GSpawnFar) || !Sees(World, R.View, C)) PutAway(R, *S, Now - 100.);
        else { GOrder = FOrder(); GOrder.Kind = EOrder::Advance; FPalmCrowdPort::NextStop(*Ped); }
    }

    {
        const double Real = FPlatformTime::Seconds();
        const float RealMs = float((Real - R.LastReal) * 1000.);
        R.LastReal = Real;
        const float Cost = RealMs - float(FApp::GetIdleTime() * 1000.);
        if (R.Frame > 1)
        {
            R.SumFrame += RealMs; R.MaxFrame = FMath::Max(R.MaxFrame, double(RealMs)); ++R.CostFrames;
            if (RealMs > 60.f) ++R.Over60;
            GEngineTimes.Look();
            if (!GEngineTimes.bSaid)
            {

                GEngineTimes.bSaid = true;
                if (!GEngineTimes.GameCycles || !GEngineTimes.GpuCycles)
                    UE_LOG(LogPalmPeople, Display, TEXT("PALM_PEOPLE timers=missing game=%d gpu=%d (GGameThreadTime, RHIGetGPUFrameCycles looked up by name; -1 in the line; the governor reads the frame's own time)"),
                        GEngineTimes.GameCycles ? 1 : 0, GEngineTimes.GpuCycles ? 1 : 0);
            }
            R.SumGame += GEngineTimes.GameMs();
            R.SumGpu += GEngineTimes.GpuMs();
        }
        const float High = CVarPalmPeopleBudget.GetValueOnGameThread();
        const bool bCapture = FApp::UseFixedTimeStep();
        static IConsoleVariable* const MaxFps = IConsoleManager::Get().FindConsoleVariable(TEXT("t.MaxFPS"));
        const float Cap = MaxFps ? FMath::Max(0.f, MaxFps->GetFloat()) : 0.f;
        if (Cap != R.Cap)
        {

            R.Cap = Cap; R.FastFor = 0.f; R.BudgetTimer = FMath::Max(R.BudgetTimer, 3.f);
            if (Cap > 0.f) R.WallMs = 1000.f / Cap;
            else if (High > 0.f) R.WallMs = FMath::Min(R.WallMs, High);
        }
        if (!bCapture && RealMs < 200.f)
        {
            R.WallMs = FMath::Lerp(R.WallMs, RealMs, .04f);
            if (Cost > 0.f) R.FrameMs = FMath::Lerp(R.FrameMs, Cost, .04f);
        }
        R.BudgetTimer -= RealMs * .001f;
        if (R.BudgetTimer <= 0.f)
        {
            R.BudgetTimer = 1.f;
            const float Before = R.Quality;
            if (High <= 0.f || bCapture) R.Quality = FMath::Min(1.f, R.Quality + .25f);
            else if (Cap > 0.f && Cap < 29.5f) R.FastFor = 0.f;
            else
            {
                const float CapMs = Cap > 0.f ? 1000.f / Cap : 0.f;
                const float Slow = FMath::Max(High, CapMs * 1.15f), Fast = FMath::Max(High * 2.f / 3.f, CapMs * 1.03f);
                if (R.WallMs > Slow) { R.Quality = FMath::Max(0.f, R.Quality - .1f); R.FastFor = 0.f; }
                else if (R.WallMs < Fast) { R.FastFor += 1.f; if (R.FastFor > (Cap > 0.f ? 5.f : 0.f)) R.Quality = FMath::Min(1.f, R.Quality + .05f); }
                else R.FastFor = 0.f;
            }
            if (R.Quality != Before) ++R.GovSteps;
        }
        int32 Able = 0;
        for (const TSharedPtr<FPalmCrowdState>& S : R.Residents) if (S->Ped.IsValid() && S->Preset != R.Double) ++Able;
        const int32 Ring = FMath::Clamp(CVarPalmPeopleRing.GetValueOnGameThread(), 0, Able);
        const int32 Least = FMath::Min(FMath::RoundToInt32(Ring * 30.f / 48.f), Ring);
        R.Target = FMath::RoundToInt32(FMath::Lerp(float(Least), float(Ring), R.Quality));
        if (R.Target != R.LastTarget)
        {
            if (R.LastTarget >= 0 && High > 0.f)
                UE_LOG(LogPalmPeople, Log, TEXT("PALM_PEOPLE_GOV target=%d was=%d q=%.2f wall_ms=%.1f cost_ms=%.1f cap=%.0f budget_ms=%.0f t=%.1f"), R.Target, R.LastTarget, R.Quality, R.WallMs, R.FrameMs, Cap, High, Now);
            R.LastTarget = R.Target;
        }
    }

    const int32 RoomRule = CVarPalmPeopleRoom.GetValueOnGameThread();
    const bool bTwins = CVarPalmPeopleTwins.GetValueOnGameThread() != 0;
    const bool bStartFront = CVarPalmPeopleStartFront.GetValueOnGameThread() != 0;
    int32 Awake = 0, AwayCount = 0;
    for (const TSharedPtr<FPalmCrowdState>& S : R.Residents) if (S->Ped.IsValid()) { if (S->bAway) ++AwayCount; else ++Awake; }
    for (const TSharedPtr<FPalmCrowdState>& Shared : R.Residents)
    {
        FPalmCrowdState& S = *Shared;
        APalmPed* Ped = S.Ped.Get();
        if (!Ped || S.bAway) continue;

        if (R.bInCar && Now >= S.NextDodge && Ped->IsAvailable())
        {
            const FVector At = Ped->GetActorLocation();
            const FVector Rel(At.X - R.CarAt.X, At.Y - R.CarAt.Y, 0.);
            const FVector Fwd = R.bCar ? R.CarDir : R.CarFwd;
            const FVector SideVec(-Fwd.Y, Fwd.X, 0.);
            const float Ahead = float(FVector::DotProduct(Rel, Fwd)), Lat = float(FVector::DotProduct(Rel, SideVec));
            const float Touch = R.CarHalfW + kCarBody;
            const FLane* L = (!S.bHeld && GLanes.IsValidIndex(S.Lane)) ? &GLanes[S.Lane] : nullptr;
            const FVector AcrossVec = L ? (L->bNorth ? FVector(0., 1., 0.) : FVector(1., 0., 0.)) : FVector::ZeroVector;
            const float Edge = L ? (L->bCurve ? PHPedMap::kPromHalf * 100.f : (L->A1 - L->A0) * .5f) - kCarBody : 0.f;
            const float Mine = L ? L->AcrossOf(At) : 0.f;
            const bool bAlong = L && R.bCar && FMath::Abs(FVector::DotProduct(AcrossVec, SideVec)) > .5 && FMath::Abs(Mine) < Edge + 150.f;
            float Lo = 0.f, Hi = 0.f;
            if (bAlong)
            {
                const float C0 = L->AcrossOf(R.CarAt), C1 = L->AcrossOf(R.CarAt + Fwd * FMath::Max(Ahead, 0.f));
                Lo = FMath::Min(C0, C1); Hi = FMath::Max(C0, C1);
            }
            bool bNeed = false, bFlank = false; float Time = 0.f, Gap = FMath::Abs(Ahead) - R.CarHalfL;
            if (FMath::Abs(At.Z - R.CarAt.Z) < 300.)
            {
                if (R.bCar)
                {
                    const float Closing = R.CarSpeed - float(FVector::DotProduct(Ped->GetVelocity(), Fwd));
                    Gap = Ahead - R.CarHalfL;
                    if (Gap > -80.f && Closing > 100.f && Gap < Closing * kCarLook + 200.f
                        && (bAlong ? (Mine > Lo - Touch - 45.f && Mine < Hi + Touch + 45.f) : FMath::Abs(Lat) < Touch + 45.f + .1f * FMath::Max(Gap, 0.f))

                        && (!GCarBand || !bAlong || FMath::Abs(Lat) < Touch + 45.f + kCarCone * FMath::Max(Gap, 0.f)))
                    {
                        bNeed = true; Time = FMath::Max(Gap, 0.f) / Closing;
                    }
                }
                if (!bNeed && FMath::Abs(Lat) < Touch + 25.f && FMath::Abs(Ahead) > R.CarHalfL - 20.f && FMath::Abs(Ahead) < R.CarHalfL + kCarBody + 50.f) bNeed = true;

                if (!bNeed && GCarBand && !R.bCar && FMath::Abs(Lat) < Touch + 10.f && FMath::Abs(Ahead) <= R.CarHalfL - 20.f) { bNeed = true; bFlank = true; }
            }
            if (bNeed)
            {
                const float Pace = 430.f * UPalmMotionLibrary::ActivePlan().SprintSpeed / 690.f;
                const bool bGoing = Now < S.DodgeUntil;
                const float Want = Touch + 65.f;
                FVector Way = FVector::ZeroVector;
                float Far = 0.f;
                bool bAcross = false;
                bool bPick = false;
                const TCHAR* Band = TEXT("-");
                if (bAlong && bNeed && Time >= 0.f && R.bCar && (Mine > Lo - Touch - 45.f && Mine < Hi + Touch + 45.f))
                {

                    auto TargetOn = [&](float To, float& Clear)
                    {
                        const float T = To < 0.f ? FMath::Max(Lo - Want, -Edge) : FMath::Min(Hi + Want, Edge);
                        Clear = To < 0.f ? Lo - T : T - Hi;
                        return T;
                    };
                    float Sign = Mine <= Lo ? -1.f : (Mine >= Hi ? 1.f : ((Lo + Edge) >= (Edge - Hi) ? -1.f : 1.f));
                    if (bGoing && !S.DodgeDir.IsNearlyZero()) Sign = FVector::DotProduct(S.DodgeDir, AcrossVec) >= 0. ? 1.f : -1.f;
                    float Clear = 0.f;
                    float T = TargetOn(Sign, Clear);
                    if (Clear < Touch + 20.f)
                    {
                        float ClearOther = 0.f;
                        const float Other = TargetOn(-Sign, ClearOther);
                        if (!bGoing && ClearOther >= Touch + 20.f && Time > .6f + FMath::Abs(Other - Mine) / Pace) { Sign = -Sign; T = Other; bAcross = true; ++R.CarAside; }
                        else if (GCarBand) { bPick = true; if (!bGoing) ++R.CarTight; }
                        else { T = Sign < 0.f ? Lo - Want : Hi + Want; if (!bGoing) ++R.CarTight; }
                    }
                    Way = AcrossVec * Sign; Far = (T - Mine) * Sign;
                }
                else
                {
                    float Sign = Lat >= 0.f ? 1.f : -1.f, To = Want;
                    if (bGoing && !S.DodgeDir.IsNearlyZero()) Sign = FVector::DotProduct(S.DodgeDir, SideVec) >= 0. ? 1.f : -1.f;
                    else if (L)
                    {

                        auto RoomOn = [&](float Side)
                        {
                            for (const float Clear : { 65.f, 40.f })
                                if (OnBand(*L, At + SideVec * (Side * (Touch + Clear) - Lat))) return Touch + Clear;
                            return 0.f;
                        };
                        const float Own = Sign;
                        To = RoomOn(Own);
                        if (To <= 0.f)
                        {
                            const float Other = RoomOn(-Own);
                            if (Other > 0.f && Time > .6f + (FMath::Abs(Lat) + Other) / Pace) { Sign = -Own; To = Other; bAcross = true; ++R.CarAside; }
                            else { To = Want; ++R.CarTight; bPick = true; }
                        }
                    }
                    Way = SideVec * Sign; Far = Sign * To - Lat * 1.f; Far = (Sign * To - Lat) * Sign;
                }
                float Past = 60.f;
                if (GCarBand && Far > 5.f)
                {

                    auto Good = [&](const FVector& P) { return (L ? OnBand(*L, P) : Walkable(float(P.Y) * .01f, float(P.X) * .01f)) && OwnFloor(World, P.X, P.Y); };
                    auto Reach = [&](const FVector& Dir, float Wanted) { float F = Wanted; while (F > 0.f && !Good(At + Dir * F)) F -= 15.f; return FMath::Max(F, 0.f); };
                    auto Off = [&](const FVector& P) { return FMath::Abs(float(FVector::DotProduct(FVector(P.X - R.CarAt.X, P.Y - R.CarAt.Y, 0.), SideVec))); };
                    bool bSet = false;
                    if (bPick && bAlong && !bGoing)
                    {

                        const float C0 = L->AcrossOf(R.CarAt);
                        if (FMath::Abs(C0) > Edge)
                        {
                            const float Away = C0 > 0.f ? -1.f : 1.f;
                            const FVector Other = AcrossVec * Away;
                            const float F = Reach(Other, FMath::Max(0.f, (Away * Edge - Mine) * Away));
                            if (F > 5.f && Time > .3f + F / Pace)
                            {
                                bAcross = FVector::DotProduct(Other, Way) < 0.; Way = Other; Far = F; Band = TEXT("away"); ++R.BandAway; bSet = true;
                            }
                        }
                    }
                    if (!bSet && bFlank && L)
                    {

                        const float OwnFar = Reach(Way, Far);
                        if (OwnFar < 30.f || FMath::Abs(Lat) + OwnFar < Touch + 25.f)
                        {
                            const FVector Head = L->Heading(1.f);
                            const float Dir = FVector::DotProduct(FVector(At.X - R.CarAt.X, At.Y - R.CarAt.Y, 0.), Head) >= 0. ? 1.f : -1.f;
                            const float F = Reach(Head * Dir, 220.f);
                            if (F > 30.f) { Way = Head * Dir; Far = F; Band = TEXT("along"); ++R.BandAlong; S.NextDodge = Now + 1.5; }
                            else { Far = 0.f; ++R.CarStay; S.NextDodge = Now + .3; }
                            bSet = true;
                        }
                    }
                    if (!bSet && (bPick || !Good(At + Way * Far)))
                    {
                        const float OwnFar = Reach(Way, Far);
                        const float OwnOff = OwnFar > 5.f ? Off(At + Way * OwnFar) : -1.f;
                        float OtherFar = 0.f, OtherOff = -1.f;
                        if (!bGoing)
                        {
                            const float Wanted = bAlong ? FMath::Clamp(Edge + FMath::Abs(Mine), 0.f, 600.f) : FMath::Min(Want + FMath::Abs(Lat), 400.f);
                            OtherFar = Reach(-Way, Wanted);

                            if (OtherFar > 5.f && (R.bCar ? Time > .6f + OtherFar / Pace : FMath::Abs(Ahead) > R.CarHalfL + kCarBody + 10.f)) OtherOff = Off(At - Way * OtherFar);
                        }
                        const float Now0 = Off(At);
                        if (OtherOff > OwnOff && OtherOff > Now0 + 5.f) { Way = -Way; Far = OtherFar; bAcross = true; Band = TEXT("other"); if (!bGoing) ++R.BandOther; }
                        else if (OwnOff > Now0 + 5.f) { Far = OwnFar; Band = TEXT("cut"); if (!bGoing) ++R.BandCut; }
                        else { Far = 0.f; if (!bGoing) ++R.CarStay; S.NextDodge = Now + .3; }
                    }
                    if (Far > 5.f) Past = 40.f;
                }
                if (Far > 5.f)
                {
                    const FVector Stay = At + Way * Far;
                    const float Rest = FMath::Clamp(Time + .8f, 1.2f, 3.f);
                    GOrder = FOrder(); GOrder.Kind = EOrder::Dodge; GOrder.Stay = Stay; GOrder.Place = Stay + Way * Past; GOrder.Rest = Rest;
                    FPalmCrowdPort::NextStop(*Ped);
                    if (!bGoing)
                    {
                        ++R.CarDodges;
                        UE_LOG(LogPalmPeople, Log, TEXT("PALM_PEOPLE_CAR dodge preset=%d at=(%.0f,%.0f) ahead_cm=%.0f beside_cm=%.0f car_kmh=%.0f seconds=%.2f step_cm=%.0f way=(%.1f,%.1f) rule=%s side=%s held=%d extra=%d t=%.1f band=%s"), S.Preset, At.X, At.Y,
                            Gap, Lat, R.bCar ? R.CarSpeed * .036f : 0.f, Time, Far, Way.X, Way.Y, bAlong ? TEXT("along") : (R.bCar ? TEXT("line") : TEXT("standing")), bAcross ? TEXT("across") : TEXT("own"), S.bHeld ? 1 : 0, S.bExtra ? 1 : 0, Now, Band);
                    }
                    S.DodgeDir = Way;
                    S.DodgeUntil = Now + Rest; S.NextDodge = FMath::Max(S.NextDodge, Now + .3); S.NextRoom = FMath::Max(S.NextRoom, Now + 1.);
                    continue;
                }
            }
        }
        if (S.bHeld)
        {

            const FVector At = Ped->GetActorLocation();
            if (FVector::DistSquared2D(At, S.PlaceRef) > FMath::Square(35.f)) { S.PlaceRef = At; S.PlaceSince = Now; }
            if (Now >= S.NextRoom)
            {
                S.NextRoom = Now + .2;
                GOrder = FOrder(); GOrder.Kind = EOrder::Clear;
                GOrder.bJoin = FVector::DistSquared2D(R.Near, R.Origin) > FMath::Square(kHeldJoin) || Now - S.PlaceSince > 5.;
                FPalmCrowdPort::NextStop(*Ped);
            }
            continue;
        }
        const FVector C = Ped->GetActorLocation();
        const float D = FVector::Dist2D(C, R.Near);

        if (!S.bPlain || FVector::DistSquared2D(C, S.PlaceRef) > FMath::Square(35.f)) { S.PlaceRef = C; S.PlaceSince = Now; S.bCounted8 = false; }
        else
        {
            const float Stood = float(Now - S.PlaceSince);
            R.StillMax = FMath::Max(R.StillMax, Stood); R.StillMaxEver = FMath::Max(R.StillMaxEver, Stood);
            if (Stood > 8.f && !S.bCounted8) { S.bCounted8 = true; ++R.Stood8; }
        }
        if (S.bWalking)
        {
            if (FVector::DistSquared2D(C, S.StillRef) > FMath::Square(35.f)) { S.StillRef = C; S.StillSince = Now; }
            const float U = GLanes.IsValidIndex(S.Lane) ? GLanes[S.Lane].AlongOf(C) : 0.f;
            if (FMath::Abs(U - S.WayRef) > 200.f) { S.WayRef = U; S.WaySince = Now; }
            else if (Now - S.WaySince > 3.)
            {

                const bool bShutIn = Now - S.TurnedAt < 12.;
                S.TurnedAt = Now;
                if (bShutIn && !SeesNow(World, R, C)) { PutAway(R, S, Now); ++R.Retired; ++R.ShutIn; --Awake; ++AwayCount; continue; }
                GOrder = FOrder(); GOrder.Kind = EOrder::Turn; GOrder.Rest = bShutIn ? 3.f : 0.f; FPalmCrowdPort::NextStop(*Ped);
                S.WayRef = U; S.WaySince = Now; ++R.Turns;
                UE_LOG(LogPalmPeople, Log, TEXT("PALM_PEOPLE_TURN preset=%d lane=%d %hs at=(%.0f,%.0f) stood=%.1f from_player=%.0f t=%.1f"), S.Preset, S.Lane,
                    GLanes.IsValidIndex(S.Lane) ? GLanes[S.Lane].Name : "", C.X, C.Y, float(Now - S.StillSince), D, Now);
            }
        }
        else
        {
            S.StillRef = C; S.StillSince = Now; S.WaySince = Now;
            S.WayRef = GLanes.IsValidIndex(S.Lane) ? GLanes[S.Lane].AlongOf(C) : 0.f;
        }

        if (S.bWalking && GLanes.IsValidIndex(S.Lane))
        {
            const FLane& L = GLanes[S.Lane];
            const float U = L.AlongOf(C);
            for (const FLane::FBlock& B : L.Blocks)
                if (B.Until > Now && B.Dir == S.Dir && (B.U - U) * S.Dir > 0.f && (B.U - U) * S.Dir < 320.f)
                {
                    GOrder = FOrder(); GOrder.Kind = EOrder::Advance; GOrder.bArrive = true; FPalmCrowdPort::NextStop(*Ped);
                    break;
                }
        }

        if (S.bWalking && !R.bOriginLeft && GStartClear > 0.f && D < 2500.f && Now >= S.NextRoom && GLanes.IsValidIndex(S.Lane))
        {
            const float Own = KeepDist(R, C, C);
            const bool bFront = bStartFront && RoomRule >= 2 && !S.bStart && InView(R.View, C);
            if (KeepDist(R, C, C + GLanes[S.Lane].Heading(S.Dir) * 450.f) < FMath::Min(bFront ? FMath::Min(GStartClear, kStartFront) : GStartClear, Own - 5.f))
            {
                GOrder = FOrder(); GOrder.Kind = EOrder::Advance; GOrder.bBack = true; GOrder.Rest = .6f;
                FPalmCrowdPort::NextStop(*Ped);
                S.NextRoom = Now + 1.5;
                ++R.StartTurns;
            }
        }

        if (RoomRule >= 2 && S.bMoved && S.bWalking && D >= 3000.f && Now > S.RoomUntil && Now >= S.NextRoom)
        {
            GOrder = FOrder(); GOrder.Kind = EOrder::Advance; GOrder.bHome = true; FPalmCrowdPort::NextStop(*Ped);
            S.NextRoom = Now + .3;
        }
        if (RoomRule > 0 && S.bWalking && D < (RoomRule >= 2 ? 3000.f : 1500.f) && Now >= S.NextRoom && GLanes.IsValidIndex(S.Lane))
        {
            const bool bNew = RoomRule >= 2;
            const FLane& L = GLanes[S.Lane];
            const float U = L.AlongOf(C), V = L.Line(S.Dir, S.Side);
            const float Out = FMath::Max(L.Half, FMath::Min((L.A1 - L.A0) * .5f - 50.f, 130.f));

            const float HeroAlong = float(FVector::DotProduct(R.HeroVelocity, L.Heading(S.Dir)));
            const float Own = FMath::Max(100.f, float(Ped->GetVelocity().Size2D()));

            float Stay[2][2], Mid[2] = { 0.f, 0.f }, RoomOf[2] = { 1.f, 1.f }, Time[2] = { 1e9f, 1e9f }; int32 Count = 0;

            auto Comes = [&](const FVector& Point, bool& bOpen, float& Seconds)
            {
                const float Ahead = (L.AlongOf(Point) - U) * S.Dir;
                Seconds = 1e9f;
                if (!bNew) { bOpen = false; return Ahead > -80.f && Ahead < 1300.f; }
                if (Ahead > -80.f)
                {

                    const float Closing = Own - HeroAlong;
                    bOpen = Closing > 20.f || Ahead < 200.f;
                    if (Closing > 20.f) Seconds = FMath::Max(Ahead, 0.f) / Closing;
                    return bOpen && Ahead < FMath::Clamp(Closing * 6.f, 1300.f, 2800.f);
                }

                const float Closing = HeroAlong - Own;
                bOpen = Closing > 40.f;
                if (bOpen) Seconds = -Ahead / Closing;
                return bOpen && -Ahead < FMath::Clamp(Closing * 6.f, 500.f, 2000.f);
            };
            auto Keep = [&](const FVector& Point, float Room, float Seconds)
            {
                const float Across = L.AcrossOf(Point);
                if (FMath::Abs(Across) < Out + Room) { Stay[Count][0] = Across - Room; Stay[Count][1] = Across + Room; Mid[Count] = Across; RoomOf[Count] = Room; Time[Count] = Seconds; ++Count; }
            };

            bool bHeroOpen = false, bLensOpen = false; float HeroTime = 1e9f, LensTime = 1e9f;
            const bool bHeroComes = Comes(R.Near, bHeroOpen, HeroTime);
            const bool bLensComes = R.bLens && Comes(R.Lens, bLensOpen, LensTime);
            if (bHeroComes || (bLensComes && bHeroOpen)) Keep(R.Near, bNew ? 110.f : 95.f, HeroTime);
            if (R.bLens && (bLensComes || (bHeroComes && bLensOpen))) Keep(R.Lens, bNew ? 135.f : 110.f, LensTime);
            auto Free = [&](float X) { for (int32 I = 0; I < Count; ++I) if (X > Stay[I][0] && X < Stay[I][1]) return false; return X >= -Out && X <= Out; };
            if (Count == 0 && bNew && S.bMoved && Now > S.RoomUntil)
            {
                GOrder = FOrder(); GOrder.Kind = EOrder::Advance; GOrder.bHome = true; FPalmCrowdPort::NextStop(*Ped);
                S.NextRoom = Now + .3;
            }
            if (Count > 0 && !bNew)
            {

                if (!Free(V))
                {
                    float Best = V, BestOff = TNumericLimits<float>::Max();
                    for (int32 I = 0; I < Count; ++I)
                        for (int32 E = 0; E < 2; ++E)
                        {
                            const float X = Stay[I][E] + (E == 0 ? -1.f : 1.f);
                            if (Free(X) && FMath::Abs(X - V) < BestOff) { Best = X; BestOff = FMath::Abs(X - V); }
                        }
                    if (BestOff < TNumericLimits<float>::Max() && BestOff > 12.f)
                    {
                        GOrder = FOrder(); GOrder.Kind = EOrder::Advance; GOrder.bShift = true; GOrder.Side = Best;
                        FPalmCrowdPort::NextStop(*Ped);
                        ++R.RoomMade;
                    }
                    S.NextRoom = Now + .3;
                }
            }
            else if (Count > 0)
            {

                const float Actual = FMath::Clamp(L.AcrossOf(C), -Out - 100.f, Out + 100.f);
                auto Worth = [&](float X, bool& bOk)
                {
                    float Clear = 1.f; bool bCross = false; bOk = true;
                    for (int32 I = 0; I < Count; ++I)
                    {
                        Clear = FMath::Min(Clear, FMath::Abs(X - Mid[I]) / RoomOf[I]);
                        if ((X - Mid[I]) * (Actual - Mid[I]) < 0.f) { bCross = true; if (Time[I] < 2.f + FMath::Abs(X - Actual) / 55.f) bOk = false; }
                    }
                    return Clear - (bCross ? .1f : 0.f) - FMath::Abs(X - Actual) * .0004f;
                };
                float Cand[7]; int32 N = 0;
                Cand[N++] = FMath::Clamp(V, -Out, Out);
                for (int32 I = 0; I < Count; ++I) { Cand[N++] = Stay[I][0] - 1.f; Cand[N++] = Stay[I][1] + 1.f; }
                Cand[N++] = -Out; Cand[N++] = Out;
                bool bPlanOk = false;
                const float PlanWorth = Worth(Cand[0], bPlanOk);
                float Best = Cand[0], BestWorth = bPlanOk ? PlanWorth + .1f : -TNumericLimits<float>::Max();
                for (int32 K = 1; K < N; ++K)
                {
                    if (Cand[K] < -Out || Cand[K] > Out) continue;
                    bool bOk = false;
                    const float W = Worth(Cand[K], bOk);
                    if (bOk && W > BestWorth) { BestWorth = W; Best = Cand[K]; }
                }
                if (BestWorth > -TNumericLimits<float>::Max() && FMath::Abs(Best - V) > 12.f)
                {
                    GOrder = FOrder(); GOrder.Kind = EOrder::Advance; GOrder.bShift = true; GOrder.Side = Best;
                    FPalmCrowdPort::NextStop(*Ped);
                    ++R.RoomMade;
                }
                S.NextRoom = Now + .3;
            }
        }
        if (Now < S.NextCheck) continue;
        S.NextCheck = Now + .5;

        if (GCarRule && S.bPlain && Now >= S.DodgeUntil && PHPedMap::IsCarriageway(float(C.Y) * .01f, float(C.X) * .01f))
        {
            if (!S.bOnRoad)
            {
                S.bOnRoad = true; ++R.OnRoad;
                UE_LOG(LogPalmPeople, Log, TEXT("PALM_PEOPLE_ROAD preset=%d lane=%d at=(%.0f,%.0f) from_player=%.0f t=%.1f"), S.Preset, S.Lane, C.X, C.Y, D, Now);
            }
            GOrder = FOrder(); GOrder.Kind = EOrder::Advance; FPalmCrowdPort::NextStop(*Ped);
        }
        else S.bOnRoad = false;

        const APalmPed* Twin = nullptr;
        if (bTwins)
        {
            float TwinSq = FMath::Square(kTwinApart);
            for (const TWeakObjectPtr<APalmPed>& Other : R.All)
                if (const APalmPed* Each = Other.Get())
                    if (Each != Ped && !Each->IsHidden() && Each->GetRosterIndex() == S.Preset)
                    {
                        const float Sq = float(FVector::DistSquared2D(Each->GetActorLocation(), C));
                        if (Sq < TwinSq) { TwinSq = Sq; Twin = Each; }
                    }
        }
        bool bRetire = false;
        if (!S.bPlain || Now - S.ThoughtAt > 1.) S.HiddenSince = Now;
        else if (S.Preset == R.Double) bRetire = !SeesNow(World, R, C);
        else if (Twin && !SeesNow(World, R, C)) { bRetire = true; ++R.TwinRetired; }
        else if (Twin && S.bWalking && Now - S.TwinTurnAt > 6. && GLanes.IsValidIndex(S.Lane)
            && FVector::DotProduct(Twin->GetActorLocation() - C, GLanes[S.Lane].Heading(S.Dir)) > 0.)
        {

            bool bMine = true;
            if (FVector::DotProduct(Twin->GetVelocity(), C - Twin->GetActorLocation()) > 100.)
                if (const TSharedPtr<FPalmCrowdState>* Their = R.ByPed.Find(Twin))
                    bMine = S.bExtra != (*Their)->bExtra ? S.bExtra : Ped->GetUniqueID() > Twin->GetUniqueID();
            if (bMine)
            {
                GOrder = FOrder(); GOrder.Kind = EOrder::Advance; GOrder.bBack = true; GOrder.Rest = .6f;
                FPalmCrowdPort::NextStop(*Ped);
                S.TwinTurnAt = Now; ++R.TwinTurns;
            }
            S.HiddenSince = Now;
        }
        else if (D > GDespawnFar) bRetire = D > GDespawnFar + 4000.f || !SeesNow(World, R, C);
        else if (Awake > R.Target && D > 3500.f && !InView(R.View, C)) bRetire = true;
        else if (D > GMidFar)
        {
            if (InView(R.View, C)) S.HiddenSince = Now;
            else bRetire = Now - S.HiddenSince > kMidHide && R.Rng.FRand() < .1f;
        }
        else S.HiddenSince = Now;
        if (bRetire) { PutAway(R, S, Now); ++R.Retired; --Awake; ++AwayCount; }
    }

    int32 Tries = R.bFill ? 3 : ((R.Frame & 3u) == 0u ? 1 : 0);
    while (Tries-- > 0 && Awake < R.Target && AwayCount > 0)
    {
        FSpawn Spawn;
        if (!FindSpawn(World, R, Focus, R.bFill ? kFillNear : GSpawnNear, R.bFill ? kFillSeen : (GSeenFrom > 0.f ? GSeenFrom : -1.f), Spawn)) { ++R.NoPoint; continue; }

        FPalmCrowdState* Next = nullptr;
        float NextApart = -1.f;
        for (const TSharedPtr<FPalmCrowdState>& S : R.Residents)
        {
            if (!S->bAway || !S->Ped.IsValid() || S->Preset == R.Double) continue;
            float Apart = TNumericLimits<float>::Max();
            for (const TWeakObjectPtr<APalmPed>& Other : R.All)
                if (const APalmPed* Twin = Other.Get())
                    if (!Twin->IsHidden() && Twin->GetRosterIndex() == S->Preset) Apart = FMath::Min(Apart, float(FVector::Dist2D(Twin->GetActorLocation(), Spawn.Place)));
            if (Hero && Hero->GetPresetIndex() == S->Preset) Apart = FMath::Min(Apart, float(FVector::Dist2D(Hero->GetActorLocation(), Spawn.Place)));
            if (!Next || Apart > NextApart || (Apart == NextApart && S->AwaySince < Next->AwaySince)) { Next = S.Get(); NextApart = Apart; }
        }
        if (!Next) break;
        if (NextApart < kTwinApart) { ++R.TwinRefused; continue; }
        GOrder = FOrder(); GOrder.Kind = EOrder::Wake; GOrder.Place = Spawn.Place; GOrder.Lane = Spawn.Lane; GOrder.Dir = Spawn.Dir; GOrder.Side = Spawn.Side;
        FPalmCrowdPort::NextStop(*Next->Ped.Get());
        Next->HiddenSince = Next->StillSince = Next->WaySince = Next->PlaceSince = Now; Next->NextCheck = Now + .5;
        Next->StillRef = Next->PlaceRef = Spawn.Place; Next->WayRef = GLanes[Spawn.Lane].AlongOf(Spawn.Place);
        ++Awake; --AwayCount;
        if (R.bFill) { ++R.FillWoken; if (Spawn.bSeen) ++R.FillInView; }
        else
        {
            ++R.Woken;

            if (Spawn.bSeen) { if (GSeenFrom > 0.f && FVector::Dist2D(Spawn.Place, R.Near) >= GSeenFrom) ++R.WokenFarInView; else ++R.WokenInView; }
        }
    }
    if (R.bFill && bRosterDone && !R.bRosterSeen) { R.bRosterSeen = true; R.FillBegan = FMath::Max(R.FillBegan, Now - 17.); }
    if (R.bFill && bRosterDone && Now - R.FillBegan > 2. && (Awake >= R.Target || Now - R.FillBegan > 20.))
    {
        R.bFill = false;
        UE_LOG(LogPalmPeople, Display, TEXT("PALM_PEOPLE first_fill_done t=%.1f %s"), Now, *Line(R, World));
    }

    if (Now >= R.NextLog)
    {
        R.NextLog = Now + 10.;
        const double N = FMath::Max(1, R.CostFrames);
        R.LineFrame = float(R.SumFrame / N); R.LineGame = float(R.SumGame / N); R.LineGpu = float(R.SumGpu / N); R.LineMax = float(R.MaxFrame); R.LineOver60 = R.Over60;
        R.SumFrame = R.SumGame = R.SumGpu = R.MaxFrame = 0.; R.CostFrames = 0; R.Over60 = 0;
        UE_LOG(LogPalmPeople, Display, TEXT("PALM_PEOPLE %s t=%.1f"), *Line(R, World), Now);
        R.StillMax = 0.f;
    }
}
