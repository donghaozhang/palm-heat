#include "PalmPoliceNear.h"
#include "PalmBelief.h"
#include "PalmHotelLobby.h"
#include "PalmVehicle.h"
#include "GulfCharacter.h"
#include "PalmController.h"
#include "PalmPed.h"
#include "PalmPoliceBeam.h"
#include "PalmPoliceCrew.h"
#include "PalmPoliceHeli.h"
#include "PalmPoliceWash.h"
#include "PalmRoster.h"
#include "PalmSound.h"
#include "PalmSquad.h"
#include "PalmViews.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/StaticMesh.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/DelayedAutoRegister.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

#include "PalmCityState.h"
#include "PalmLightPlan.h"
#include "PalmMap.h"
#include "PalmMapBeachTraffic.h"
#include "PalmMapBeach_Lanes.inl"

namespace
{
TAutoConsoleVariable<int32> CVarPoliceLost(TEXT("palm.Police.Lost"), 1, TEXT("0: police cars that have lost him still know where he is (as before). 1: they go to where they last saw him"));

TAutoConsoleVariable<int32> CVarPoliceFresh(TEXT("palm.Police.Fresh"), 1, TEXT("0: police cars follow the whole of his track from where it began, however old (as before). 1: they take it up where it passes them last, and come from behind him"));

TAutoConsoleVariable<int32> CVarPolicePark(TEXT("palm.Police.Park"), 1, TEXT("0: the truck goes round whoever stands before it wherever there is room, over the kerb and between the tables too, and stops there (as before). 1: it keeps to the road, or waits"));

bool Believes(const UWorld* World) { return World && FPalmBelief::On() && CVarPoliceLost.GetValueOnGameThread() != 0; }
// Whom nobody has seen for a while. The cars know no more of him than the place where he was then.
const AGulfCharacter* LostHim(const UWorld* World)
{
    if (!World || CVarPoliceLost.GetValueOnGameThread() == 0) return nullptr;
    const APalmController* const PC = Cast<APalmController>(World->GetFirstPlayerController());
    const AGulfCharacter* const Hero = PC ? PC->GetHero() : nullptr;
    return Hero && Hero->GetWantedLevel() > 0 && (Hero->IsSearching() || (Believes(World) && FPalmBelief::Of(*World).Lost())) ? Hero : nullptr;
}
FVector WhereHeIs(const APawn& Pawn)
{
    if (Believes(Pawn.GetWorld())) return FPalmBelief::Of(*Pawn.GetWorld()).At;
    const AGulfCharacter* const Lost = LostHim(Pawn.GetWorld());
    return Lost ? Lost->GetLastKnownPosition() : Pawn.GetActorLocation();
}
// And how he goes there, as far as they can tell.
FVector HowHeGoes(const APawn& Pawn)
{
    if (Believes(Pawn.GetWorld())) return FPalmBelief::Of(*Pawn.GetWorld()).Goes;
    double Turns = 0.;
    const APalmVehicle* const His = Cast<APalmVehicle>(&Pawn);
    return LostHim(Pawn.GetWorld()) ? FVector::ZeroVector : His ? FPalmPoliceNear::Moves(*His, Turns) : Pawn.GetVelocity();
}

int32 GPalmPoliceNear = 1;
bool GPalmPoliceNearRead = false;
FAutoConsoleVariableRef CVarPalmPoliceNear(TEXT("palm.PoliceNear"), GPalmPoliceNear,
    TEXT("POLICE-NEAR: 1 = after a shot one patrol car is put on a lane 70 to 90 m from him where his camera does not look, its bar flashes while it answers, and it follows a car he drives at up to 95 km/h, 12 to 25 m behind; 0 = as before."));

float GPalmPoliceNearLamp = 1.f, GPalmPoliceNearLight = 1.f, GPalmPoliceNearBar = 1.f, GPalmPoliceNearHead = 1.f;
int32 GPalmPoliceNearBarTest = 0, GPalmPoliceLens = 1, GPalmPoliceDim = 1, GPalmPoliceRow = 1, GPalmPoliceHush = 1, GPalmPoliceMind = 1;
FAutoConsoleVariableRef CVarPalmPoliceMind(TEXT("palm.PoliceSwat.Mind"), GPalmPoliceMind, TEXT("0: the truck turns round to and fro without a look at who stands there (as before). 1: it stops before them and goes the other way"));
FAutoConsoleVariableRef CVarPalmPoliceHush(TEXT("palm.Police.Hush"), GPalmPoliceHush, TEXT("0: the siren of a police car wails on when it stands before him (as before). 1: it falls silent there while he is on foot, and the bar goes on flashing"));
FAutoConsoleVariableRef CVarPalmPoliceRow(TEXT("palm.Police.Row"), GPalmPoliceRow, TEXT("0: a police car on a call waits behind those who stand at a red light until they drive on (as before)"));
float GPalmPoliceNightShare = .45f;
FAutoConsoleVariableRef CVarPalmPoliceDim(TEXT("palm.Police.Dim"), GPalmPoliceDim, TEXT("0: the bar and the lamps of a police car on a call are as bright at night as in the evening, and the glow at the bar has a white heart (as before)"));
FAutoConsoleVariableRef CVarPalmPoliceNightShare(TEXT("palm.Police.Dim.Night"), GPalmPoliceNightShare, TEXT("What is left at night of how bright a police car's bar and head lamps shine in the evening, 0 to 1. The two glows before the bar go by palm.PoliceNear.LampGain, and the light on the street stays"));
FAutoConsoleVariableRef CVarPalmPoliceLens(TEXT("palm.Police.Lens"), GPalmPoliceLens, TEXT("0: a police car's lamps get back what they showed when its bar was made, which may be the glow of the bar itself (as before)"));
FAutoConsoleVariableRef CVarPalmPoliceNearLamp(TEXT("palm.PoliceNear.LampGain"), GPalmPoliceNearLamp, TEXT("POLICE-NEAR: times the ini's glow of the two cards at the bar."));
FAutoConsoleVariableRef CVarPalmPoliceNearLight(TEXT("palm.PoliceNear.LightGain"), GPalmPoliceNearLight, TEXT("POLICE-NEAR: times the ini's candelas of the bar's two point lights."));
FAutoConsoleVariableRef CVarPalmPoliceNearBar(TEXT("palm.PoliceNear.BarGain"), GPalmPoliceNearBar, TEXT("POLICE-NEAR: times the ini's value of the bar material's own scalar On."));
FAutoConsoleVariableRef CVarPalmPoliceNearHead(TEXT("palm.PoliceNear.HeadGain"), GPalmPoliceNearHead, TEXT("POLICE-NEAR: times the ini's value of the body lamps' own scalar Lights."));
FAutoConsoleVariableRef CVarPalmPoliceNearBarTest(TEXT("palm.PoliceNear.BarTest"), GPalmPoliceNearBarTest, TEXT("POLICE-NEAR, for a look only: 1 lights the bar of every Police Cruiser whether it answers a call or not."));

int32 GPalmPoliceStrobe = 1;
FAutoConsoleVariableRef CVarPalmPoliceStrobe(TEXT("palm.Police.Strobe"), GPalmPoliceStrobe, TEXT("0: at a police car's bar hangs one ball of light, red and blue in turn, and all cars change over together (as before). 1: two flashes on each side, small and bright at the lens with a faint haze around it, and every car keeps its own time"));

int32 GPalmPoliceSwat = 0;
FAutoConsoleVariableRef CVarPalmPoliceSwat(TEXT("palm.PoliceSwat"), GPalmPoliceSwat,
    TEXT("POLICE-SWAT (needs palm.PoliceNear 1): 1 = when his wanted level rises to 2 or more the parked Police SWAT Truck is put on a lane where his camera does not look, as the patrol car is, and chases him beside the patrol car; 0 = as before (default). Start switch -PalmPoliceSwat=1."));
float GPalmPoliceSwatTop = 3000.f, GPalmPoliceSwatMotor = 700.f, GPalmPoliceSwatHoldMin = 1200.f, GPalmPoliceSwatHoldMax = 2200.f, GPalmPoliceSwatStand = 1500.f, GPalmPoliceSwatSide = 600.f;
FAutoConsoleVariableRef CVarPalmPoliceSwatTop(TEXT("palm.PoliceSwat.Top"), GPalmPoliceSwatTop, TEXT("POLICE-SWAT: the truck's top pace on the call, cm/s (the table's heavy class has 1900). Read when it joins."));
FAutoConsoleVariableRef CVarPalmPoliceSwatMotor(TEXT("palm.PoliceSwat.Motor"), GPalmPoliceSwatMotor, TEXT("POLICE-SWAT: the truck's motor on the call, cm/s2 (the table's heavy class has 255). Read when it joins."));
FAutoConsoleVariableRef CVarPalmPoliceSwatHoldMin(TEXT("palm.PoliceSwat.HoldMin"), GPalmPoliceSwatHoldMin, TEXT("POLICE-SWAT: the near end of the truck's hold behind a car he drives, cm."));
FAutoConsoleVariableRef CVarPalmPoliceSwatHoldMax(TEXT("palm.PoliceSwat.HoldMax"), GPalmPoliceSwatHoldMax, TEXT("POLICE-SWAT: the far end of the truck's hold behind a car he drives, cm (it settles in the middle)."));
FAutoConsoleVariableRef CVarPalmPoliceSwatStand(TEXT("palm.PoliceSwat.Stand"), GPalmPoliceSwatStand, TEXT("POLICE-SWAT: how far from him the truck stops while he is on foot, cm."));
FAutoConsoleVariableRef CVarPalmPoliceSwatSide(TEXT("palm.PoliceSwat.Side"), GPalmPoliceSwatSide, TEXT("POLICE-SWAT: the sideways acceleration the truck allows itself in a turn, cm/s2 (its pace in a turn follows from it and the wheel's angle)."));
TWeakObjectPtr<APalmVehicle> GPalmPoliceSwatUnit;
TWeakObjectPtr<const APalmVehicle> GPalmPoliceSwatWaitsFor;
TWeakObjectPtr<const AActor> GPalmPoliceSwatPasses;
float GPalmPoliceSwatTopWas = 0.f, GPalmPoliceSwatMotorWas = 0.f, GPalmPoliceSwatBaseMotorWas = 0.f;
bool GPalmPoliceSwatOtherSideOnly = false;
int32 GPalmPoliceSwatDiag = 0;
FAutoConsoleVariableRef CVarPalmPoliceSwatDiag(TEXT("palm.PoliceSwat.Diag"), GPalmPoliceSwatDiag, TEXT("POLICE-SWAT: 1 = a log line for what stands at a place the truck could not be put (start switch -PalmPoliceSwatDiag=1). It changes nothing."));

int32 GPalmPoliceSwatFrom = 0;
FAutoConsoleVariableRef CVarPalmPoliceSwatFrom(TEXT("palm.PoliceSwat.From"), GPalmPoliceSwatFrom,
    TEXT("POLICE-SWAT: the side of him the truck is put on. 0 = as before: any lane 70 to 90 m off, the other side than the patrol car first (default). 1 = only up his own avenue (+X of him: on Ocean Drive NORTH of him, heading south), -1 = only down it. With 1 or -1 it waits up to 10 s for a free place on that side, never takes one on the other, and the patrol car is put on the same side BEHIND the truck. Start switch -PalmPoliceSwatFrom=1."));
struct FPalmSwatCrumb { FVector At; float Pace; };
TArray<FPalmSwatCrumb> GPalmSwatTrail;
TWeakObjectPtr<const APalmVehicle> GPalmSwatTrailOf;
int32 GPalmSwatTrailAt[2] = {0, 0};
int32 GPalmSwatTrailSeen = 0;           // so many of them somebody has seen him make
/** So many of them the police know. The rest is kept all the same, so that there is no gap in it once he is seen again. */
int32 SwatTrailEnd(const UWorld* World)
{
    const bool bEnds = LostHim(World) || (Believes(World) && FPalmBelief::Of(*World).How != FPalmBelief::EHow::Sees);
    return bEnds ? FMath::Min(GPalmSwatTrailSeen, GPalmSwatTrail.Num()) : GPalmSwatTrail.Num();
}
float GPalmSwatTruckPath = 0.f, GPalmSwatTruckBend = -1.f;
uint64 GPalmSwatTruckTrailFrame = 0;

float GPalmPoliceSwatBrake = 0.f, GPalmPoliceSwatBrakeWas = 0.f;
int32 GPalmPoliceSwatRoom = 0;

struct FPalmPoliceNearSet
{

    float PutMin = 7000.f, PutMax = 9000.f, NearRoad = 9000.f, Roll = 1100.f, ClearCars = 1600.f, FreeAhead = 2500.f, ViewMargin = 10.f, TrySeconds = 0.f;

    float Top = 2639.f, HoldMin = 1200.f, HoldMax = 2500.f, HoldGain = .9f, CornerBrake = 650.f, PivotRate = 110.f;

    float FlashHz = 2.f, LampSize = 95.f, LampFar = 2000.f, LampGrow = 2.3f, LightRadius = 1500.f;
    float Lamp[3] = {36000.f, 1600.f, 180.f}, Light[3] = {640000.f, 8000.f, 190.f}, Bar[3] = {3200.f, 160.f, 24.f}, Head[3] = {3200.f, 160.f, 24.f};
    int32 RedLeft = 1;
} GSet;

constexpr double Avenues[] = {-16000., -10100., 0.};
constexpr double Streets[] = {-19200., -15000., 0., 15000., 19200.};
constexpr double LaneOff = 163.;

double RoadDistance(const FVector& Car, const FVector& Him)
{
    for (double Y : Avenues) { if (FMath::Abs(Car.Y - Y) < 600. && FMath::Abs(Him.Y - Y) < 1200.) return FVector::Dist2D(Car, Him); }
    for (double X : Streets) { if (FMath::Abs(Car.X - X) < 600. && FMath::Abs(Him.X - X) < 1200.) return FVector::Dist2D(Car, Him); }
    return FMath::Abs(Car.X - Him.X) + FMath::Abs(Car.Y - Him.Y);
}

namespace ClipPolice
{
int32 GAsked = -1;
bool GLive = false;
float GGlow = .5f, GLight = .2f, GHead = .5f;
bool Asked()
{
    if (GAsked < 0) { int32 V = 0; FParse::Value(FCommandLine::Get(), TEXT("-PalmClipPolice="), V); GAsked = V == 1 ? 1 : 0; }
    return GAsked == 1;
}
bool On(const UWorld* World) { return Asked() && World && PalmMap::Of(World).bLanes; }

struct FLaneCm { FVector2D A, B, Dir; double Len; };
FLaneCm Lane(int32 I)
{
    const PalmMapBeach::FLane& L = PalmMapBeach::Lanes[I];
    FLaneCm R;
    R.A = FVector2D(double(L.az) * 100., double(L.ax) * 100.); R.B = FVector2D(double(L.bz) * 100., double(L.bx) * 100.);
    R.Len = (R.B - R.A).Size(); R.Dir = (R.B - R.A) / FMath::Max(R.Len, 1.);
    return R;
}

int32 NearestLane(const FVector& P, double Wide, double Slack, const FVector2D* Heading, double& OutAlong, double& OutSide)
{
    int32 Best = -1;
    double BestOff = Wide;
    for (int32 I = 0; I < PalmMapBeach::LaneCount; ++I)
    {
        const FLaneCm L = Lane(I);
        const FVector2D To(P.X - L.A.X, P.Y - L.A.Y);
        const double Along = FVector2D::DotProduct(To, L.Dir);
        if (Along < -Slack || Along > L.Len + Slack) continue;
        if (Heading && FVector2D::DotProduct(*Heading, L.Dir) < .5) continue;
        const double Side = To.X * -L.Dir.Y + To.Y * L.Dir.X;

        const double Beyond = Along < 0. ? -Along : (Along > L.Len ? Along - L.Len : 0.);
        const double Off = FMath::Abs(Side) + Beyond * .25;
        if (Off < BestOff) { BestOff = Off; Best = I; OutAlong = Along; OutSide = Side; }
    }
    return Best;
}
FVector LanePoint(int32 I, double Along, double Side, double Z)
{
    const FLaneCm L = Lane(I);
    const FVector2D P = L.A + L.Dir * Along + FVector2D(-L.Dir.Y, L.Dir.X) * Side;
    return FVector(P.X, P.Y, Z);
}

// So far something may be shifted to its left and right there until its side is over the kerb. Goes: which way it looks. False: that is no lane, or it stands across it.
bool Room(const FVector& P, const FVector& Goes, double Half, double& Left, double& Right)
{
    const FVector2D Heading = FVector2D(Goes).GetSafeNormal();
    double Along = 0., Side = 0.;
    const int32 I = NearestLane(P, 900., 600., &Heading, Along, Side);
    if (I < 0 || FVector2D::DotProduct(Lane(I).Dir, Heading) < .8) return false;
    const PalmMapBeach::FLane& L = PalmMapBeach::Lanes[I];
    double Other = 110.;                        // as far as the kerb on the other side, if somebody comes from there
    if (L.uturn >= 0 && L.uturn < PalmMapBeach::LaneCount && L.uturn != I)
    {
        const FLaneCm B = Lane(L.uturn), A = Lane(I);
        Other = FMath::Abs((B.A.X - A.A.X) * -A.Dir.Y + (B.A.Y - A.A.Y) * A.Dir.X) + FMath::Min(double(PalmMapBeach::Lanes[L.uturn].kerbRoom) * 100., 235.);
    }
    Right = FMath::Min(double(L.kerbRoom) * 100., 235.) - Side - Half;
    Left = Other + Side - Half;
    return true;
}

// Beyond the kerb of the street it is in.
bool OverKerb(const FVector& P)
{
    double Along = 0., Side = 0.;
    const int32 I = NearestLane(P, 1500., 0., nullptr, Along, Side);
    return I >= 0 && Side > FMath::Min(double(PalmMapBeach::Lanes[I].kerbRoom) * 100., 235.);
}

FVector OnCarriageway(FVector P)
{
    double Along = 0., Side = 0.;
    const int32 I = NearestLane(P, 3000., 0., nullptr, Along, Side);
    if (I < 0 || Side <= -40.) return P;
    const FLaneCm L = Lane(I);
    const FVector2D Right(-L.Dir.Y, L.Dir.X);
    P.X += Right.X * (-40. - Side); P.Y += Right.Y * (-40. - Side);
    return P;
}
}

namespace Law
{
bool GOtherLane = false;
bool GTruckDue = false;
TWeakObjectPtr<APalmVehicle> GCar;
TWeakObjectPtr<APalmVehicle> GLeft[2];
const FVector Homes[2] = {FVector(-5138.5, -5466., -17.6), FVector(-6513.5, -5472., -17.6)};

bool On()
{
    static const bool bAsked = []
    {
        int32 Asked = -1, Hud = 0;
        if (FParse::Value(FCommandLine::Get(), TEXT("-PalmLaw="), Asked)) return Asked != 0;
        FParse::Value(FCommandLine::Get(), TEXT("-PalmClipHud="), Hud);
        return Hud == 0;
    }();
    return bAsked && ClipPolice::GLive;
}

bool Round(int32 First, TArray<int32>& Out)
{
    int32 From[PalmMapBeach::LaneCount];
    for (int32& F : From) F = -1;
    TArray<int32> Queue;
    Queue.Add(First);
    for (int32 Q = 0; Q < Queue.Num(); ++Q)
    {
        const int32 I = Queue[Q];
        const FVector2D D = ClipPolice::Lane(I).Dir;
        TArray<int32> Next(PalmMapBeach::Lanes[I].next, PalmMapBeach::Lanes[I].nextCount);
        Next.StableSort([D](const int32& A, const int32& B) { return FVector2D::CrossProduct(D, ClipPolice::Lane(A).Dir) > FVector2D::CrossProduct(D, ClipPolice::Lane(B).Dir); });
        for (const int32 N : Next)
        {
            if (N == First)
            {
                for (int32 K = I; ; K = From[K]) { Out.Insert(K, 0); if (K == First) break; }
                return true;
            }
            if (PalmMapBeach::Lanes[N].exit || From[N] >= 0) continue;
            From[N] = I; Queue.Add(N);
        }
    }
    return false;
}
}

FVector SwatOnCarriageway(FVector P)
{
    if (UPalmHotelLobby::Around(P)) return P;
    if (ClipPolice::GLive) return ClipPolice::OnCarriageway(P);
    double OffAvenue = 1.e9, OffStreet = 1.e9, AvenueY = 0., StreetX = 0.;
    for (double Y : Avenues) { if (FMath::Abs(P.Y - Y) < OffAvenue) { OffAvenue = FMath::Abs(P.Y - Y); AvenueY = Y; } }
    for (double X : Streets) { if (FMath::Abs(P.X - X) < OffStreet) { OffStreet = FMath::Abs(P.X - X); StreetX = X; } }

    const double Keep = double(LaneOff) - 40.;
    if (OffAvenue < 700. && OffStreet >= 900.) P.Y = FMath::Clamp(P.Y, AvenueY - Keep, AvenueY + Keep);
    else if (OffStreet < 700. && OffAvenue >= 900.) P.X = FMath::Clamp(P.X, StreetX - Keep, StreetX + Keep);
    return P;
}

bool SwatOnTrail(const FVector& Here, const APalmVehicle& His, int32& At, float Look, FVector& OutNext, float& OutPath, float& OutBendPace, float Pace)
{
    const int32 All = GPalmSwatTrail.Num(), N = SwatTrailEnd(His.GetWorld());
    if (GPalmSwatTrailOf.Get() != &His || N < 3) return false;
    At = FMath::Clamp(At, 0, All - 1);
    while (At + 1 < All && FVector::DistSquared2D(GPalmSwatTrail[At + 1].At, Here) <= FVector::DistSquared2D(GPalmSwatTrail[At].At, Here)) ++At;
    const bool bFresh = CVarPoliceFresh.GetValueOnGameThread() != 0;
    if (bFresh && (GFrameCounter + (&At == &GPalmSwatTrailAt[0] ? 0 : 7)) % 15 == 0)
    {
        // He has been round here since: from the newest place of his track that is as near as any other, not all the loops before it once more.
        int32 Newest = At;
        double Least = FMath::Square(1000.);
        for (int32 I = At + 15; I < N; ++I)
            if (const double Away = FVector::DistSquared2D(GPalmSwatTrail[I].At, Here); Away < Least || (Away < FMath::Square(500.))) { Least = FMath::Min(Least, Away); Newest = I; }
        if (Newest != At)
        {
            UE_LOG(LogTemp, Display, TEXT("PALM_POLICETRACK newer at=%d of=%d was=%d here=(%.0f,%.0f) t=%.2f"), Newest, All, At, Here.X, Here.Y, His.GetWorld()->GetTimeSeconds());
            At = Newest;
        }
    }
    if (At >= N)
    {
        // Already past the place where he was last seen, for it takes three seconds until they know that they have lost him: straight on, and stop.
        OutNext = GPalmSwatTrail[FMath::Min(At + 9, All - 1)].At;
        OutPath = 0.f;
        OutBendPace = -1.f;
        return true;
    }
    float Path = float(FVector::Dist2D(GPalmSwatTrail[At].At, Here));
    OutNext = GPalmSwatTrail[At].At;
    bool bHave = Path >= Look;
    for (int32 I = At; I + 1 < N; ++I)
    {
        Path += float(FVector::Dist2D(GPalmSwatTrail[I + 1].At, GPalmSwatTrail[I].At));
        if (!bHave) { OutNext = GPalmSwatTrail[I + 1].At; bHave = Path >= Look; }
    }
    const FVector HisAt = WhereHeIs(His);        // when they have lost him his tracks end where he was last seen
    Path += float(FVector::Dist2D(HisAt, GPalmSwatTrail[N - 1].At));
    if (!bHave) OutNext = HisAt;
    OutPath = Path;
    OutBendPace = -1.f;
    const int32 To = FMath::Min(N - 1, At + FMath::Clamp(FMath::RoundToInt32(Pace * .011f), 9, 24));
    if (To > At + 4)
    {
        const FVector D0 = (GPalmSwatTrail[At + 2].At - GPalmSwatTrail[At].At).GetSafeNormal2D();
        float Slowest = 1.e9f;
        bool bBend = false;
        for (int32 I = At + 2; I + 2 <= To; ++I)
        {
            const FVector D = (GPalmSwatTrail[I + 2].At - GPalmSwatTrail[I].At).GetSafeNormal2D();
            if (FVector::DotProduct(D, D0) < (ClipPolice::GLive ? .77 : .94)) bBend = true;
            Slowest = FMath::Min(Slowest, GPalmSwatTrail[I].Pace);
        }
        // Not yet when the bend is still far off: it would creep all the way there.
        if (bBend && (!bFresh || FVector::DistSquared2D(GPalmSwatTrail[At].At, Here) < FMath::Square(2000.))) OutBendPace = Slowest;
    }
    return true;
}

FDelayedAutoRegisterHelper GPalmPoliceNearStart(EDelayedRegisterRunPhase::EndOfEngineInit, [] { FPalmPoliceNear::Value(); });
}

struct FPalmPoliceNear::FView
{
    FVector Loc = FVector::ZeroVector, Fwd = FVector::ForwardVector, Right = FVector::RightVector, Up = FVector::UpVector;
    double TanH = 1., TanV = .5625;
    float Fov = 90.f, Yaw = 0.f;
    bool bOk = false;

    static FView Of(const APlayerController& PC)
    {
        FView V;
        const APlayerCameraManager* Cam = PC.PlayerCameraManager;
        if (!Cam) return V;
        V.Loc = Cam->GetCameraLocation();
        const FRotator Rot = Cam->GetCameraRotation();
        const FRotationMatrix M(Rot);
        V.Fwd = M.GetUnitAxis(EAxis::X); V.Right = M.GetUnitAxis(EAxis::Y); V.Up = M.GetUnitAxis(EAxis::Z);
        V.Fov = Cam->GetFOVAngle(); V.Yaw = float(Rot.Yaw);
        double Aspect = 16. / 9.;
        if (GEngine && GEngine->GameViewport && GEngine->GameViewport->Viewport)
        {
            const FIntPoint Size = GEngine->GameViewport->Viewport->GetSizeXY();
            if (Size.X > 0 && Size.Y > 0) Aspect = double(Size.X) / double(Size.Y);
        }
        if (const ULocalPlayer* const Man = PC.GetLocalPlayer(); Man && Man->Size.X > 0. && Man->Size.Y > 0.) Aspect *= Man->Size.X / Man->Size.Y;       // the part of the window that is his: with palm.Twin 1 two cameras share it
        const double Half = FMath::DegreesToRadians(FMath::Clamp(double(V.Fov) * .5, 5., 80.));
        const double Margin = FMath::DegreesToRadians(double(GSet.ViewMargin));
        V.TanH = FMath::Tan(FMath::Min(Half + Margin, 1.5));
        V.TanV = FMath::Tan(FMath::Min(FMath::Atan(FMath::Tan(Half) / Aspect) + Margin, 1.5));
        V.bOk = true;
        return V;
    }
    bool InPicture(const FVector& P) const
    {
        const FVector To = P - Loc;
        const double Ahead = FVector::DotProduct(To, Fwd);
        if (Ahead <= 1.) return false;
        return FMath::Abs(FVector::DotProduct(To, Right)) <= Ahead * TanH && FMath::Abs(FVector::DotProduct(To, Up)) <= Ahead * TanV;
    }
};

struct FPalmPoliceNear::FBar
{
    TArray<TWeakObjectPtr<UMaterialInstanceDynamic>> Siren, Head;
    TArray<float> SirenWas, HeadWas, HeadThen;      // Then: what the lamps showed when the bar came on, if that was at night
    TWeakObjectPtr<UStaticMeshComponent> Card[2];
    TWeakObjectPtr<UMaterialInstanceDynamic> Glow[2];
    TWeakObjectPtr<UPointLightComponent> Light[2];
    TWeakObjectPtr<UAudioComponent> Wail;
    TWeakObjectPtr<UStaticMeshComponent> Haze[2];   // the faint glow around a lens that flashes
    TWeakObjectPtr<UMaterialInstanceDynamic> HazeGlow[2];
    FVector Ends[2] = {FVector::ZeroVector, FVector::ZeroVector}, Lens[2] = {FVector::ZeroVector, FVector::ZeroVector};        // where a ball hangs, and where the lenses are
    float GlowOwn = 1.f, Deep = 1.f, Shift = 0.f, Rate = 1.f;
    bool bMade = false, bLit = false, bWails = false, bStrobe = false;
    bool bThrows = false;                           // its two lamps are made to light walls and people (PalmPoliceWash.cpp)
    double StoodSince = -1.;                        // before him, the siren out
    int32 Phase = -2;
    FString What;
};

namespace
{
TMap<TWeakObjectPtr<APalmVehicle>, FPalmPoliceNear::FBar> GPalmPoliceNearBars;
}

int32 FPalmPoliceNear::Value()
{
    if (!GPalmPoliceNearRead)
    {
        GPalmPoliceNearRead = true;
        FConfigFile Ini;
        Ini.Read(FPaths::ProjectConfigDir() / TEXT("DefaultPalmPoliceNear.ini"));
        const TCHAR* From = TEXT("code");
        const TCHAR* S = TEXT("PalmPoliceNear");
        int32 Wanted = 0;
        if (Ini.GetInt(S, TEXT("PoliceNear"), Wanted)) { GPalmPoliceNear = Wanted; From = TEXT("config"); }
        if (FParse::Value(FCommandLine::Get(), TEXT("-PalmPoliceNear="), Wanted)) { GPalmPoliceNear = Wanted; From = TEXT("command-line"); }
        const auto Read = [&Ini, S](const TCHAR* Key, float& Out) { float X = 0.f; if (Ini.GetFloat(S, Key, X)) Out = X; };
        Read(TEXT("PutMin"), GSet.PutMin); Read(TEXT("PutMax"), GSet.PutMax); Read(TEXT("NearRoad"), GSet.NearRoad); Read(TEXT("Roll"), GSet.Roll);
        Read(TEXT("ClearCars"), GSet.ClearCars); Read(TEXT("FreeAhead"), GSet.FreeAhead); Read(TEXT("ViewMargin"), GSet.ViewMargin); Read(TEXT("TrySeconds"), GSet.TrySeconds);
        Read(TEXT("Top"), GSet.Top); Read(TEXT("HoldMin"), GSet.HoldMin); Read(TEXT("HoldMax"), GSet.HoldMax); Read(TEXT("HoldGain"), GSet.HoldGain); Read(TEXT("CornerBrake"), GSet.CornerBrake); Read(TEXT("PivotRate"), GSet.PivotRate);
        Read(TEXT("FlashHz"), GSet.FlashHz); Read(TEXT("LampSize"), GSet.LampSize); Read(TEXT("LampFar"), GSet.LampFar); Read(TEXT("LampGrow"), GSet.LampGrow); Read(TEXT("LightRadius"), GSet.LightRadius);
        Read(TEXT("LampDay"), GSet.Lamp[0]); Read(TEXT("LampSunset"), GSet.Lamp[1]); Read(TEXT("LampNight"), GSet.Lamp[2]);
        Read(TEXT("LightDay"), GSet.Light[0]); Read(TEXT("LightSunset"), GSet.Light[1]); Read(TEXT("LightNight"), GSet.Light[2]);
        Read(TEXT("BarDay"), GSet.Bar[0]); Read(TEXT("BarSunset"), GSet.Bar[1]); Read(TEXT("BarNight"), GSet.Bar[2]);
        Read(TEXT("HeadDay"), GSet.Head[0]); Read(TEXT("HeadSunset"), GSet.Head[1]); Read(TEXT("HeadNight"), GSet.Head[2]);
        Ini.GetInt(S, TEXT("RedLeft"), GSet.RedLeft);
        CVarPalmPoliceNear->Set(GPalmPoliceNear, ECVF_SetByCode);
        FWorldDelegates::OnWorldPostActorTick.AddStatic(&FPalmPoliceNear::WorldTick);
        UE_LOG(LogTemp, Display, TEXT("PALM_POLICENEAR start value=%d from=%s put %.0f-%.0f cm near_road %.0f roll %.0f top %.0f hold %.0f-%.0f gain %.2f flash_hz %.1f lamp %.0f/%.0f/%.0f light %.0f/%.0f/%.0f bar %.1f/%.1f/%.1f head %.1f/%.1f/%.1f red_left=%d try_s %.1f"),
            GPalmPoliceNear, From, GSet.PutMin, GSet.PutMax, GSet.NearRoad, GSet.Roll, GSet.Top, GSet.HoldMin, GSet.HoldMax, GSet.HoldGain, GSet.FlashHz,
            GSet.Lamp[0], GSet.Lamp[1], GSet.Lamp[2], GSet.Light[0], GSet.Light[1], GSet.Light[2], GSet.Bar[0], GSet.Bar[1], GSet.Bar[2],
            GSet.Head[0], GSet.Head[1], GSet.Head[2], GSet.RedLeft, GSet.TrySeconds);

        {
            int32 SwatWanted = 0;
            const TCHAR* SwatFrom = TEXT("code");
            FParse::Value(FCommandLine::Get(), TEXT("-PalmPoliceSwatDiag="), GPalmPoliceSwatDiag);
            FParse::Value(FCommandLine::Get(), TEXT("-PalmPoliceSwatFrom="), GPalmPoliceSwatFrom);
            FParse::Value(FCommandLine::Get(), TEXT("-PalmPoliceSwatHoldMin="), GPalmPoliceSwatHoldMin);
            FParse::Value(FCommandLine::Get(), TEXT("-PalmPoliceSwatHoldMax="), GPalmPoliceSwatHoldMax);
            FParse::Value(FCommandLine::Get(), TEXT("-PalmPoliceSwatStand="), GPalmPoliceSwatStand);
            FParse::Value(FCommandLine::Get(), TEXT("-PalmPoliceSwatTop="), GPalmPoliceSwatTop);
            FParse::Value(FCommandLine::Get(), TEXT("-PalmPoliceSwatMotor="), GPalmPoliceSwatMotor);
            FParse::Value(FCommandLine::Get(), TEXT("-PalmPoliceSwatBrake="), GPalmPoliceSwatBrake);
            FParse::Value(FCommandLine::Get(), TEXT("-PalmPoliceSwatRoom="), GPalmPoliceSwatRoom);
            if (FParse::Value(FCommandLine::Get(), TEXT("-PalmPoliceSwat="), SwatWanted)) { CVarPalmPoliceSwat->Set(SwatWanted, ECVF_SetByCode); SwatFrom = TEXT("command-line"); }

            if (GPalmPoliceSwat != 0 || ClipPolice::Asked())

            UE_LOG(LogTemp, Display, TEXT("PALM_POLICESWAT start value=%d from=%s top %.0f motor %.0f hold %.0f-%.0f stand %.0f side %.0f put_side %d brake %.0f room %d"), GPalmPoliceSwat, SwatFrom,
                GPalmPoliceSwatTop, GPalmPoliceSwatMotor, GPalmPoliceSwatHoldMin, GPalmPoliceSwatHoldMax, GPalmPoliceSwatStand, GPalmPoliceSwatSide, GPalmPoliceSwatFrom, GPalmPoliceSwatBrake, GPalmPoliceSwatRoom);
        }

    }
    return GPalmPoliceNear;
}

void FPalmPoliceNear::FleetSpawned(UWorld* World)
{
    if (!On() || !World) return;

    const UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
    const UMaterialInterface* Glow = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/BlastFx/Materials/M_PalmGlow.M_PalmGlow"));
    int32 Units = 0;
    for (TActorIterator<APalmVehicle> It(World); It; ++It) { if (It->bPatrolUnit && It->Kind == EPalmVehicleKind::Car) ++Units; }
    UE_LOG(LogTemp, Display, TEXT("PALM_POLICENEAR fleet patrol_cars=%d plane=%d glow=%d"), Units, Plane ? 1 : 0, Glow ? 1 : 0);
}

void FPalmPoliceNear::SwatTrailStep(const APawn* Pawn)
{
    const APalmVehicle* His = Cast<APalmVehicle>(Pawn);
    if (GPalmPoliceSwat == 0 || (!GPalmPoliceSwatUnit.IsValid() && !CarAlone()  ) || !His || !His->Driver || !His->IsRoadVehicle() || His == GPalmPoliceSwatUnit.Get())
    {
        if (GPalmSwatTrail.Num() != 0 || GPalmSwatTrailOf.IsValid()) { GPalmSwatTrail.Reset(); GPalmSwatTrailOf = nullptr; GPalmSwatTrailAt[0] = GPalmSwatTrailAt[1] = GPalmSwatTrailSeen = 0; }
        return;
    }
    if (GPalmSwatTrailOf.Get() != His) { GPalmSwatTrail.Reset(); GPalmSwatTrailOf = His; GPalmSwatTrailAt[0] = GPalmSwatTrailAt[1] = GPalmSwatTrailSeen = 0; }
    const FVector At = His->GetActorLocation();
    if (GPalmSwatTrail.Num() == 0 || FVector::DistSquared2D(GPalmSwatTrail.Last().At, At) >= FMath::Square(100.))
    {
        if (GPalmSwatTrail.Num() >= 6000) { GPalmSwatTrail.RemoveAt(0, 1000); GPalmSwatTrailAt[0] = FMath::Max(0, GPalmSwatTrailAt[0] - 1000); GPalmSwatTrailAt[1] = FMath::Max(0, GPalmSwatTrailAt[1] - 1000); GPalmSwatTrailSeen = FMath::Max(0, GPalmSwatTrailSeen - 1000); }
        GPalmSwatTrail.Add({At, float(His->Road.Velocity.Size2D())});
    }
    // Each time one of them sees him the place is written down anew: up to here they know his way.
    static FVector Known = FVector::ZeroVector;
    const APalmController* const PC = Cast<APalmController>(His->GetWorld()->GetFirstPlayerController());
    if (const AGulfCharacter* const Hero = PC ? PC->GetHero() : nullptr; Hero && Hero->GetLastKnownPosition() != Known)
    {
        Known = Hero->GetLastKnownPosition();
        GPalmSwatTrailSeen = GPalmSwatTrail.Num();
    }
}

bool FPalmPoliceNear::Seen(UWorld& World, const FView& View, const APalmVehicle& V, const FVector& Centre, float Yaw, const FCollisionQueryParams& Query, int32* OutInPicture)
{
    if (OutInPicture) *OutInPicture = 0;
    if (!View.bOk) return true;
    const FVector E = V.Hull->GetUnscaledBoxExtent();
    const FRotationMatrix M(FRotator(0., double(Yaw), 0.));
    const FVector F = M.GetUnitAxis(EAxis::X) * E.X, R = M.GetUnitAxis(EAxis::Y) * E.Y;
    const double Low = -E.Z * .5, High = E.Z + 45.;
    FVector Points[10];
    int32 N = 0;
    for (double Sx : {-1., 1.}) for (double Sy : {-1., 1.}) for (double Z : {Low, High}) Points[N++] = Centre + F * Sx + R * Sy + FVector(0., 0., Z);
    Points[N++] = Centre;
    Points[N++] = Centre + FVector(0., 0., High);
    int32 In = 0;
    bool bSeen = false;
    for (const FVector& P : Points)
    {
        if (!View.InPicture(P)) continue;
        ++In;
        FHitResult Hit;
        const double Away = FVector::Dist(View.Loc, P);

        const bool bCovered = World.LineTraceSingleByObjectType(Hit, View.Loc, P, FCollisionObjectQueryParams(ECC_WorldStatic), Query)
            && Hit.Distance > 250.f && double(Hit.Distance) < Away - 60.;
        if (!bCovered) bSeen = true;
    }
    if (OutInPicture) *OutInPicture = In;
    return bSeen;
}

bool FPalmPoliceNear::TryPut(UWorld& World, APlayerController& PC, APawn& Pawn, int32 Level, bool bSwat)
{
    const FVector Him = WhereHeIs(Pawn);
    const bool bClip = ClipPolice::On(&World);
    const FView View = FView::Of(PC);
    const unsigned long long Frame = (unsigned long long)GFrameCounter;
    const double Now = World.GetTimeSeconds();
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmPoliceNear), false);
    Query.AddIgnoredActor(&Pawn);
    if (const APalmController* Palm = Cast<APalmController>(&PC)) { if (const AGulfCharacter* Hero = Palm->GetHero()) Query.AddIgnoredActor(Hero); }

    const auto Join = [](APalmVehicle* Unit)
    {
        GPalmPoliceSwatUnit = Unit;
        GPalmPoliceSwatTopWas = Unit->Road.TopSpeed; GPalmPoliceSwatMotorWas = Unit->Road.MotorAcceleration;
        Unit->Road.TopSpeed = FMath::Max(Unit->Road.TopSpeed, GPalmPoliceSwatTop);
        Unit->Road.MotorAcceleration = FMath::Max(Unit->Road.MotorAcceleration, GPalmPoliceSwatMotor);

        GPalmPoliceSwatBaseMotorWas = Unit->BaseMotorAcceleration;
        Unit->BaseMotorAcceleration = FMath::Max(Unit->BaseMotorAcceleration, GPalmPoliceSwatMotor);
        GPalmPoliceSwatBrakeWas = Unit->Road.BrakeDeceleration;
        if (GPalmPoliceSwatBrake > 0.f) Unit->Road.BrakeDeceleration = FMath::Max(Unit->Road.BrakeDeceleration, GPalmPoliceSwatBrake);
        Unit->bPatrolUnit = true;
    };

    APalmVehicle* Unit = nullptr;
    double UnitAway = 1.e12;
    int32 Units = 0, Busy = 0, InPicture = 0;
    for (TActorIterator<APalmVehicle> It(&World); It; ++It)
    {
        APalmVehicle& V = **It;

        bool bCandidate = bSwat ? (V.ModelId == TEXT("SwatTruck") && !V.bPatrolUnit) : (V.bPatrolUnit && &V != GPalmPoliceSwatUnit.Get());

        if (bClip && !bSwat) bCandidate = V.ModelId == TEXT("PoliceCruiser") && &V != GPalmPoliceSwatUnit.Get() && !ChaseSpare(V);

        if (!bCandidate || V.Kind != EPalmVehicleKind::Car) continue;
        ++Units;
        if (V.IsHidden() || V.Driver || &V == &Pawn || V.IsBoarding() || V.Walker.IsValid()) { ++Busy; continue; }
        const FVector At = V.GetActorLocation();
        const double Road = RoadDistance(At, Him);
        if (!bSwat && !bClip   && Road <= double(GSet.NearRoad))
        {
            UE_LOG(LogTemp, Display, TEXT("PALM_POLICENEAR none reason=near unit=%s at (%.0f,%.0f) road %.0f him (%.0f,%.0f) level %d frame %llu t=%.3f"),
                *V.GetName(), At.X, At.Y, Road, Him.X, Him.Y, Level, Frame, Now);
            return true;
        }
        FCollisionQueryParams Mine = Query;
        Mine.AddIgnoredActor(&V);
        if (Seen(World, View, V, At, float(V.GetActorRotation().Yaw), Mine))
        {
            ++InPicture;

            if (!Law::On() || &V != Law::GLeft[bSwat ? 0 : 1].Get() || FVector::DistSquared2D(At, Him) > 6000. * 6000.) continue;
            V.Route.Reset(); V.NextStop = 0;
            FPalmPoliceCrew::Go(V);
            RoundOver(V);
            if (bSwat) Join(&V); else { V.bPatrolUnit = true; Law::GCar = &V; }
            V.PoliceUpdate = 0.f; V.DrivePolice(0.f);
            UE_LOG(LogTemp, Display, TEXT("PALM_LAW back on the call unit=%s id=%s at (%.0f,%.0f) dist %.0f t=%.3f"), *V.GetName(), *V.ModelId, At.X, At.Y, FVector::Dist2D(At, Him), Now);
            return true;
        }
        const double Away = FVector::Dist2D(At, Him);
        if (Away < UnitAway) { UnitAway = Away; Unit = &V; }
    }
    if (!Unit)
    {
        if (!bSwat || GPalmPoliceSwatDiag != 0)
        UE_LOG(LogTemp, Display, TEXT("PALM_POLICENEAR none reason=%s patrol_cars=%d busy=%d in_picture=%d him (%.0f,%.0f) level %d frame %llu t=%.3f"),
            InPicture ? TEXT("unit-in-picture") : TEXT("no-free-unit"), Units, Busy, InPicture, Him.X, Him.Y, Level, Frame, Now);
        return false;
    }

    struct FSpot { FVector At, Fwd; double Road, Away; };
    TArray<FSpot, TInlineAllocator<64>> Spots;
    static const double Radii[] = {8000., 7500., 8500., 7100., 8900.};
    static const double SwatRadii[] = {8000., 7500., 8500., 7100., 8900., 7300., 7700., 8200., 8700.};

    static const double SideTruckRadii[] = {8000., 7500., 8500., 7100., 8900., 7300., 7700., 8200., 8700., 6700., 9300., 6300., 9700., 5900., 10100., 5500., 10500., 11000.};
    static const double SideCarRadii[] = {8000., 8500., 8900., 9300., 9700., 10100., 10500., 11000., 11500., 12000., 12500., 7500., 7100.};
    const bool bSideRadii = GPalmPoliceSwat != 0 && GPalmPoliceSwatFrom != 0;
    for (double R : bSideRadii ? (bSwat ? MakeArrayView(SideTruckRadii) : MakeArrayView(SideCarRadii)) : MakeArrayView(bSwat ? SwatRadii : Radii, bSwat ? UE_ARRAY_COUNT(SwatRadii) : UE_ARRAY_COUNT(Radii)))
    {
        if (!bSideRadii && (R < double(GSet.PutMin) || R > double(GSet.PutMax))) continue;
        for (double Y0 : Avenues) for (double S : {-1., 1.})
        {
            const double LaneY = Y0 - S * LaneOff, Dy = LaneY - Him.Y;
            if (FMath::Abs(Dy) >= R) continue;
            const double X = Him.X + S * FMath::Sqrt(R * R - Dy * Dy);
            if (FMath::Abs(X) > 19200. - 600.) continue;
            bool bJunction = false;
            for (double X0 : Streets) bJunction |= FMath::Abs(X - X0) < 900.;
            if (!bJunction) Spots.Add({FVector(X, LaneY, 0.), FVector(-S, 0., 0.), 0., R});
        }
        for (double X0 : Streets) for (double S : {-1., 1.})
        {
            const double LaneX = X0 + S * LaneOff, Dx = LaneX - Him.X;
            if (FMath::Abs(Dx) >= R) continue;
            const double Y = Him.Y + S * FMath::Sqrt(R * R - Dx * Dx);
            if (Y > -600. || Y < -16000. + 600.) continue;
            bool bJunction = false;
            for (double Y0 : Avenues) bJunction |= FMath::Abs(Y - Y0) < 900.;
            if (!bJunction) Spots.Add({FVector(LaneX, Y, 0.), FVector(0., -S, 0.), 0., R});
        }
    }

    if (bClip)
    {
        Spots.Reset();
        double HimAlong = 0., HimSide = 0.;
        int32 Own = ClipPolice::NearestLane(Him, 3000., 600., nullptr, HimAlong, HimSide);

        if (Own < 0 && Law::On()) Own = ClipPolice::NearestLane(Him, 11000., 2600., nullptr, HimAlong, HimSide);
        // He drives on the wrong side of the road: behind him, not towards him.
        const APalmVehicle* const HisCar = CVarPoliceFresh.GetValueOnGameThread() != 0 ? Cast<APalmVehicle>(&Pawn) : nullptr;
        if (const FVector HisWay = !HisCar ? FVector::ZeroVector : Believes(&World) ? HowHeGoes(Pawn) : HisCar->Road.Velocity; HisWay.Size2D() > 500.)
        {
            const FVector2D Goes = FVector2D(HisWay).GetSafeNormal();
            double Along = 0., Side = 0.;
            if (const int32 With = ClipPolice::NearestLane(Him, 3000., 600., &Goes, Along, Side); With >= 0) Own = With;
        }
        for (const int32 Street : {Own, Own >= 0 && Law::GOtherLane ? PalmMapBeach::Lanes[Own].uturn : -1})
        {
            if (Street < 0) continue;
            const ClipPolice::FLaneCm L = ClipPolice::Lane(Street);
            const FVector2D ToHim(Him.X - L.A.X, Him.Y - L.A.Y);
            HimAlong = FVector2D::DotProduct(ToHim, L.Dir); HimSide = ToHim.X * -L.Dir.Y + ToHim.Y * L.Dir.X;
            for (double R : bSwat ? MakeArrayView(SideTruckRadii) : MakeArrayView(SideCarRadii))
            {
                if (R <= FMath::Abs(HimSide) + 100.) continue;
                const FVector2D P = L.A + L.Dir * (HimAlong - FMath::Sqrt(R * R - HimSide * HimSide));
                for (int32 K = 0; K < PalmMapBeach::LaneCount; ++K)
                {
                    const ClipPolice::FLaneCm M = ClipPolice::Lane(K);
                    if (FVector2D::DotProduct(M.Dir, L.Dir) < .99) continue;
                    const FVector2D To = P - M.A;
                    const double Along = FVector2D::DotProduct(To, M.Dir), Side = To.X * -M.Dir.Y + To.Y * M.Dir.X;
                    if (Along < 600. || Along > M.Len - 600. || FMath::Abs(Side) > 60.) continue;
                    Spots.Add({FVector(P.X, P.Y, 0.), FVector(L.Dir.X, L.Dir.Y, 0.), 0., R});
                    break;
                }
            }
        }
        for (FSpot& Spot : Spots) Spot.Road = FVector::Dist2D(Spot.At, Him);
    }
    else

    for (FSpot& Spot : Spots) Spot.Road = RoadDistance(Spot.At, Him);
    Spots.StableSort([](const FSpot& A, const FSpot& B) { return A.Road < B.Road; });

    const FVector From = Unit->GetActorLocation();
    const double UnitGround = From.Z - double(Unit->GroundOffset);
    const FVector Extent = Unit->Hull->GetUnscaledBoxExtent();
    FCollisionQueryParams Mine = Query;
    Mine.AddIgnoredActor(Unit);

    const APalmVehicle* SwatOther = nullptr;
    if (bSwat && GPalmPoliceSwatOtherSideOnly)
        for (TActorIterator<APalmVehicle> It(&World); It && !SwatOther; ++It) { if (It->bPatrolUnit && It->bResponding && It->Kind == EPalmVehicleKind::Car && *It != Unit) SwatOther = *It; }

    const bool bSide = GPalmPoliceSwat != 0 && GPalmPoliceSwatFrom != 0;
    const double SideSign = GPalmPoliceSwatFrom > 0 ? 1. : -1.;
    double SideAvenue = 0., SideOff = 1.e9;
    for (double Y : Avenues) { if (FMath::Abs(Him.Y - Y) < SideOff) { SideOff = FMath::Abs(Him.Y - Y); SideAvenue = Y; } }
    const APalmVehicle* SideTruck = (bSide && !bSwat) ? GPalmPoliceSwatUnit.Get() : nullptr;
    int32 Tried = 0, SeenSpots = 0, Blocked = 0;
    int32 Why[4] = {};
    for (int32 Pass = 0; Pass < 2; ++Pass)
    for (const FSpot& Spot : Spots)
    {
        if (Pass == 0) ++Tried;

        if (bClip)
        {
            if (SideTruck && FVector::DotProduct(SideTruck->GetActorLocation() - Spot.At, Spot.Fwd) < 1500.) continue;
        }
        else

        if (bSide)
        {
            if (FMath::Abs(Spot.At.Y - SideAvenue) > 200. || (Spot.At.X - Him.X) * SideSign <= 0. || Spot.Fwd.X * SideSign >= 0.) continue;
            if (SideTruck && (Spot.At.X - SideTruck->GetActorLocation().X) * SideSign < 1500.) continue;
        }
        else
        if (SwatOther && FVector::DotProduct((Spot.At - Him).GetSafeNormal2D(), (SwatOther->GetActorLocation() - Him).GetSafeNormal2D()) > -.5) continue;
        FHitResult Floor;
        FVector Place = Spot.At;
        Place.Z = UnitGround;
        if (!Unit->Surface(Place, Floor) || FMath::Abs(Floor.ImpactPoint.Z - UnitGround) > 60.) { if (Pass == 0) { ++Blocked; ++Why[0]; } continue; }
        Place.Z = Floor.ImpactPoint.Z + double(Unit->GroundOffset) + 2.;
        const float Yaw = float(Spot.Fwd.Rotation().Yaw);
        int32 Points = 0;
        if (Seen(World, View, *Unit, Place, Yaw, Mine, &Points)) { if (Pass == 0) ++SeenSpots; continue; }
        if ((Pass == 0) != (Points == 0)) continue;
        const FRotator Facing(0., double(Yaw), 0.);
        if (World.OverlapBlockingTestByChannel(Place + FVector(0., 0., 12.), Facing.Quaternion(), ECC_Pawn, FCollisionShape::MakeBox(Extent), Mine))
        {
            ++Blocked; ++Why[1];
            if (bSwat && GPalmPoliceSwatDiag != 0)
            {
                TArray<FOverlapResult> Found;
                World.OverlapMultiByChannel(Found, Place + FVector(0., 0., 12.), Facing.Quaternion(), ECC_Pawn, FCollisionShape::MakeBox(Extent), Mine);
                for (int32 I = 0; I < FMath::Min(Found.Num(), 3); ++I)
                    UE_LOG(LogTemp, Display, TEXT("PALM_POLICESWAT diag stands at (%.0f,%.0f) pass=%d actor=%s component=%s block=%d at (%.0f,%.0f,%.0f)"), Place.X, Place.Y, Pass + 1, *GetNameSafe(Found[I].GetActor()), *GetNameSafe(Found[I].GetComponent()),
                        Found[I].bBlockingHit ? 1 : 0, Found[I].GetComponent() ? Found[I].GetComponent()->Bounds.Origin.X : 0., Found[I].GetComponent() ? Found[I].GetComponent()->Bounds.Origin.Y : 0., Found[I].GetComponent() ? Found[I].GetComponent()->Bounds.Origin.Z : 0.);
            }
            continue;
        }
        const FVector Nose = Place + Spot.Fwd * (Extent.X + 60.) + FVector(0., 0., 12.);

        const bool bCalm = bSwat || bSide;
        const double FreeAhead = bCalm ? 1200. : double(GSet.FreeAhead), ClearCars = bCalm ? 1100. : double(GSet.ClearCars);
        const float Roll = bCalm ? FMath::Min(GSet.Roll, 650.f) : GSet.Roll;
        if (World.SweepTestByChannel(Nose, Nose + Spot.Fwd * FreeAhead, Facing.Quaternion(), ECC_Pawn,
            FCollisionShape::MakeBox(FVector(40., Extent.Y, Extent.Z * .8)), Mine)) { ++Blocked; ++Why[2]; continue; }

        bool bCarNear = false;
        const FVector Side(-Spot.Fwd.Y, Spot.Fwd.X, 0.);
        for (TActorIterator<APalmVehicle> It(&World); It && !bCarNear; ++It)
        {
            if (*It == Unit || It->IsHidden()) continue;
            const FVector To = It->GetActorLocation() - Place;
            bCarNear = FMath::Abs(FVector::DotProduct(To, Side)) < 230. && FMath::Abs(FVector::DotProduct(To, Spot.Fwd)) < ClearCars;
        }
        if (bCarNear) { ++Blocked; ++Why[3]; continue; }

        Unit->SetActorLocationAndRotation(Place, Facing, false, nullptr, ETeleportType::TeleportPhysics);
        Unit->Road.ResetMotion();
        Unit->Road.Velocity = Spot.Fwd * double(Roll);
        Unit->Speed = Roll; Unit->VerticalSpeed = 0.f; Unit->Throttle = Unit->Steering = 0.f;
        Unit->RoadWaypoint = FVector::ZeroVector;
        FPalmPoliceCrew::Go(*Unit);                 // where it stood the last time is over
        RoundOver(*Unit);
        if (Law::On()) { Unit->Route.Reset(); Unit->NextStop = 0; }
        Unit->SetActorTickEnabled(true);
        UE_LOG(LogTemp, Display, TEXT("PALM_POLICENEAR put unit=%s id=%s from (%.0f,%.0f) to (%.0f,%.0f) yaw %.0f dist %.0f road %.0f was %.0f seen=0 in_picture_points=%d pass=%d spots=%d tried=%d seen_spots=%d blocked=%d level %d him (%.0f,%.0f) in_car=%d cam (%.0f,%.0f,%.0f) cam_yaw %.0f fov %.0f frame %llu t=%.3f"),
            *Unit->GetName(), *Unit->ModelId, From.X, From.Y, Place.X, Place.Y, Yaw, FVector::Dist2D(Place, Him), Spot.Road, FVector::Dist2D(From, Him), Points, Pass + 1,
            Spots.Num(), Tried, SeenSpots, Blocked, Level, Him.X, Him.Y, Cast<APalmVehicle>(&Pawn) ? 1 : 0, View.Loc.X, View.Loc.Y, View.Loc.Z, View.Yaw, View.Fov, Frame, Now);

        if (bSwat)
        {
            Join(Unit);
            UE_LOG(LogTemp, Display, TEXT("PALM_POLICESWAT joined unit=%s id=%s at (%.0f,%.0f) yaw %.0f dist %.0f mass %.0f top %.0f>%.0f motor %.0f>%.0f hold %.0f-%.0f stand %.0f not_free: surface=%d stands=%d road_before=%d car_in_lane=%d unit_ground %.1f box (%.0f,%.0f,%.0f) frame %llu t=%.3f"),
                *Unit->GetName(), *Unit->ModelId, Place.X, Place.Y, Yaw, FVector::Dist2D(Place, Him), Unit->Road.MassKg, GPalmPoliceSwatTopWas, Unit->Road.TopSpeed,
                GPalmPoliceSwatMotorWas, Unit->Road.MotorAcceleration, GPalmPoliceSwatHoldMin, GPalmPoliceSwatHoldMax, GPalmPoliceSwatStand, Why[0], Why[1], Why[2], Why[3], UnitGround, Extent.X, Extent.Y, Extent.Z, Frame, Now);
        }

        if (bClip && !bSwat) { Unit->bPatrolUnit = true; Law::GCar = Unit; }
        Unit->PoliceUpdate = 0.f;
        Unit->DrivePolice(0.f);
        return true;
    }
    if ((!bSwat && !bSide) || GPalmPoliceSwatDiag != 0)
    UE_LOG(LogTemp, Display, TEXT("PALM_POLICENEAR none reason=no-place unit=%s at (%.0f,%.0f) spots=%d seen_spots=%d blocked=%d him (%.0f,%.0f) cam_yaw %.0f fov %.0f level %d frame %llu t=%.3f"),
        *Unit->GetName(), From.X, From.Y, Spots.Num(), SeenSpots, Blocked, Him.X, Him.Y, View.Yaw, View.Fov, Level, Frame, Now);
    return false;
}

void FPalmPoliceNear::WorldTick(UWorld* World, ELevelTick, float)
{
    if (!World || !World->IsGameWorld() || !On()) return;
    static TWeakObjectPtr<UWorld> Known;
    static int32 Last = 0;
    static bool bDone = false, bOpen = false;
    static double OpenedAt = 0.;
    if (Known.Get() != World) { Known = World; Last = 0; bDone = bOpen = false; GPalmPoliceNearBars.Reset(); }
    Sirens();
    FPalmPoliceWash::Rest();
    FPalmPoliceCrew::Tick(*World, World->GetTimeSeconds());

    ClipPolice::GLive = ClipPolice::On(World);
    if (ClipPolice::GLive)
    {
        static TWeakObjectPtr<UWorld> ClipKnown;
        if (ClipKnown.Get() != World)
        {
            ClipKnown = World;
            if (GPalmPoliceSwat == 0) CVarPalmPoliceSwat->Set(1, ECVF_SetByCode);
            if (GPalmPoliceSwatFrom == 0) GPalmPoliceSwatFrom = 1;
            FParse::Value(FCommandLine::Get(), TEXT("-PalmClipPoliceGlow="), ClipPolice::GGlow);
            FParse::Value(FCommandLine::Get(), TEXT("-PalmClipPoliceLight="), ClipPolice::GLight);
            FParse::Value(FCommandLine::Get(), TEXT("-PalmClipPoliceHead="), ClipPolice::GHead);
            int32 Trucks = 0, Cruisers = 0;
            for (TActorIterator<APalmVehicle> It(World); It; ++It) { if (It->ModelId == TEXT("SwatTruck")) ++Trucks; else if (It->ModelId == TEXT("PoliceCruiser")) ++Cruisers; }
            UE_LOG(LogTemp, Display, TEXT("PALM_CLIPPOLICE start value=1 map=%s lanes=%d wanted_rises=1 swat=%d from=%d trucks=%d cruisers=%d top %.0f motor %.0f brake %.0f hold %.0f-%.0f stand %.0f lights: glow %.0f light %.0f bar %.0f head %.0f (shares %.2f %.2f %.2f of the night's)"),
                PalmMap::Of(World).Key, PalmMapBeach::LaneCount, GPalmPoliceSwat, GPalmPoliceSwatFrom, Trucks, Cruisers, GPalmPoliceSwatTop, GPalmPoliceSwatMotor, GPalmPoliceSwatBrake,
                GPalmPoliceSwatHoldMin, GPalmPoliceSwatHoldMax, GPalmPoliceSwatStand, GSet.Lamp[2] * ClipPolice::GGlow, GSet.Light[2] * ClipPolice::GLight, GSet.Bar[2], GSet.Head[2] * ClipPolice::GHead,
                ClipPolice::GGlow, ClipPolice::GLight, ClipPolice::GHead);
        }
    }

    {
        static TArray<APalmVehicle*> Look;
        if (Law::On() && Believes(World))
        {
            ChaseOut(Look);
            for (APalmVehicle* const U : {GPalmPoliceSwatUnit.Get(), Law::GCar.Get()}) if (U) Look.AddUnique(U);
            FPalmBelief::Eyes(*World, Look);
        }
        FPalmPoliceBeam::Tick(*World, Look);            // without any of them the lamps go out
        FPalmPoliceHeli::Tick(*World, Law::On() && Believes(World));
        Look.Reset();
    }
    ChaseStep(*World);

    APalmController* PC = Cast<APalmController>(World->GetFirstPlayerController());
    const AGulfCharacter* Hero = PC ? PC->GetHero() : nullptr;
    APawn* Pawn = PC ? PC->GetPawn() : nullptr;
    if (!Hero || !Pawn || Hero->IsDead()) return;

    if (Law::On() && !Hero->IsActorTickEnabled()) PC->GetHero()->StarsGoDown();
    const int32 Level = Hero->GetWantedLevel();
    const double Now = World->GetTimeSeconds();
    if (Level <= 0) bDone = bOpen = false;
    // The stars may go one by one. With a single one left nobody is sent, and when there are two again the car that was sent before may have gone or be far away.
    else if (Level >= 2 && Last == 1 && bDone && Law::On() && (!Law::GCar.IsValid() || Law::GCar->IsHidden() || FVector::Dist2D(Law::GCar->GetActorLocation(), Pawn->GetActorLocation()) > 9000.)) bDone = false;
    if (Level >= 2 && Last < 2 && !bDone && !bOpen)
    {
        bOpen = true; OpenedAt = Now;
        UE_LOG(LogTemp, Display, TEXT("PALM_POLICENEAR rise level %d>%d him (%.0f,%.0f) frame %llu t=%.3f"), Last, Level,
            Pawn->GetActorLocation().X, Pawn->GetActorLocation().Y, (unsigned long long)GFrameCounter, Now);
    }

    const bool bLaw = Law::On();
    const bool bTryNow = !bLaw || (Level >= 2 && (Now - OpenedAt < 2. || GFrameCounter % 15 == 0));
    // While he drives the chase brings its own patrol cars, and the truck later on. If too few of them are here when he gets out, these come then.
    const bool bTryCar = bTryNow && !ChaseBrings(*Pawn), bTryTruck = bTryNow && !ChaseHoldsTruck(*Pawn, Level);

    Law::GOtherLane = bLaw && Now - OpenedAt > (Cast<APalmVehicle>(Pawn) ? 1.5 : 8.);

    struct FStood { FVector At = FVector::ZeroVector; double From = 0.; };
    static FStood Stood[2];
    static bool bAgain = false;

    double OnAlong = 0., OnSide = 0.;
    const bool bOnStreet = bLaw && ClipPolice::NearestLane(Pawn->GetActorLocation(), 3000., 600., nullptr, OnAlong, OnSide) >= 0;
    const auto Stuck = [&](const APalmVehicle* U, FStood& S)
    {
        const FVector At = U ? U->GetActorLocation() : FVector::ZeroVector;
        if (!bLaw || Level < 2 || !U || !U->bPatrolUnit || U->IsHidden() || ChaseHas(*U) || !Cast<APalmVehicle>(Pawn) || !bOnStreet || Now < S.From || FVector::Dist2D(At, S.At) > 300. || FVector::Dist2D(At, Pawn->GetActorLocation()) < 4500.) { S.At = At; S.From = Now; }
        if (Now - S.From < 4. || Hero->IsSearching()) return false;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmLawAgain), false);
        Query.AddIgnoredActor(Pawn); Query.AddIgnoredActor(Hero); Query.AddIgnoredActor(U);
        return !Seen(*World, FView::Of(*PC), *U, At, float(U->GetActorRotation().Yaw), Query);
    };
    if (Level <= 0) bAgain = false;
    if (Stuck(Law::GCar.Get(), Stood[1])) { bOpen = bAgain = true; bDone = false; OpenedAt = Stood[1].From = Now; }
    if (bOpen && !bDone && bTryCar && GPalmPoliceSwat != 0 && GPalmPoliceSwatFrom != 0)
    {

        if (GPalmPoliceSwatUnit.IsValid() || Now - OpenedAt >= 10. || (bAgain && !Law::GTruckDue))
        {
            const bool bHad = TryPut(*World, *PC, *Pawn, Level);
            if (bHad || (!bLaw && Now - OpenedAt >= 20.))
            {
                if (!bHad) UE_LOG(LogTemp, Display, TEXT("PALM_POLICESWAT patrol car not put: no free place on side %d behind the truck within 20 s frame %llu t=%.3f"), GPalmPoliceSwatFrom, (unsigned long long)GFrameCounter, Now);
                bDone = true; bOpen = false;
            }
        }
    }
    else
    if (bOpen && !bDone && bTryCar)
    {
        const bool bHad = TryPut(*World, *PC, *Pawn, Level);
        if (bHad || Now - OpenedAt >= double(GSet.TrySeconds)) { bDone = true; bOpen = false; }
    }

    {
        static bool bSwatOpen = false, bSwatDone = false;
        static double SwatOpenedAt = 0.;
        static TWeakObjectPtr<UWorld> SwatKnown;
        if (SwatKnown.Get() != World) { SwatKnown = World; bSwatOpen = bSwatDone = false; GPalmPoliceSwatUnit = nullptr; Law::GCar = Law::GLeft[0] = Law::GLeft[1] = nullptr; }
        if (Level <= 0 || (bLaw && Level >= 2 && Last == 1 && !GPalmPoliceSwatUnit.IsValid())) bSwatOpen = bSwatDone = false;
        if (GPalmPoliceSwat != 0 && Level >= 2 && Last < 2 && !bSwatDone && !bSwatOpen && !GPalmPoliceSwatUnit.IsValid()) { bSwatOpen = true; SwatOpenedAt = Now; }
        if (bSwatOpen && bTryTruck && GPalmPoliceSwat != 0)
        {
            const bool bSide = GPalmPoliceSwatFrom != 0;
            GPalmPoliceSwatOtherSideOnly = !bSide && Now - SwatOpenedAt < 6.;
            const bool bPut = TryPut(*World, *PC, *Pawn, Level, true) && GPalmPoliceSwatUnit.IsValid();
            if (bPut || (!bLaw && Now - SwatOpenedAt >= (bSide ? 10. : 8.)))
            {
                if (!bPut) UE_LOG(LogTemp, Display, TEXT("PALM_POLICESWAT not put: no free place within %.0f s side %d him (%.0f,%.0f) frame %llu t=%.3f"), bSide ? 10. : 8., GPalmPoliceSwatFrom, Pawn->GetActorLocation().X, Pawn->GetActorLocation().Y, (unsigned long long)GFrameCounter, Now);
                bSwatDone = true; bSwatOpen = false;
            }
        }
        if (APalmVehicle* Truck = GPalmPoliceSwatUnit.Get())
        {
            const bool bTaken = Truck->Driver || Truck->IsBoarding() || !Truck->bPatrolUnit;
            const bool bWreck = Wreck(*Truck);
            const bool bStuck = !bTaken && !bWreck && Stuck(Truck, Stood[0]);
            // It was on its way to a man on foot, and he has driven off with too few stars for it: it turns back, and is sent again when they are there.
            static double EarlySince = 0.;
            const bool bEarly = bLaw && Level > 0 && !bTaken && !bWreck && Cast<APalmVehicle>(Pawn) && ChaseHoldsTruck(*Pawn, Level) && !Truck->bCrewOut && !Truck->Walker.IsValid();
            if (!bEarly || Now < EarlySince) EarlySince = Now;
            const bool bBack = bEarly && Now - EarlySince > .5;
            if (bTaken || bWreck || bStuck || bBack || GPalmPoliceSwat == 0 || (Level <= 0 && !Truck->bResponding))
            {
                Truck->Road.TopSpeed = GPalmPoliceSwatTopWas; Truck->Road.MotorAcceleration = GPalmPoliceSwatMotorWas;
                if (GPalmPoliceSwatBaseMotorWas > 0.f) Truck->BaseMotorAcceleration = GPalmPoliceSwatBaseMotorWas;
                if (GPalmPoliceSwatBrakeWas > 0.f) Truck->Road.BrakeDeceleration = GPalmPoliceSwatBrakeWas;
                if (!bTaken) { Truck->bPatrolUnit = Truck->bResponding = false; Truck->Throttle = Truck->Steering = 0.f; Truck->RoadWaypoint = FVector::ZeroVector; }
                if (bWreck || bStuck) Truck->Road.ResetMotion();
                else if (bLaw && !bTaken) Leave(*Truck);
                if (bStuck) { bSwatOpen = true; bSwatDone = false; SwatOpenedAt = OpenedAt = Now; }
                else if (bBack) { bSwatOpen = true; bSwatDone = false; SwatOpenedAt = Now; }
                UE_LOG(LogTemp, Display, TEXT("PALM_POLICESWAT released unit=%s why=%s at (%.0f,%.0f) top %.0f motor %.0f frame %llu t=%.3f"), *Truck->GetName(),
                    bWreck ? TEXT("blown-up") : bTaken ? TEXT("taken") : bStuck ? TEXT("stuck") : bBack ? TEXT("too-few-stars") : GPalmPoliceSwat == 0 ? TEXT("switch-off") : TEXT("call-over"), Truck->GetActorLocation().X, Truck->GetActorLocation().Y,
                    Truck->Road.TopSpeed, Truck->Road.MotorAcceleration, (unsigned long long)GFrameCounter, Now);
                GPalmPoliceSwatUnit = nullptr;
            }
        }

        if (APalmVehicle* Car = bLaw ? Law::GCar.Get() : nullptr)
        {
            const bool bTaken = Car->Driver || Car->IsBoarding() || !Car->bPatrolUnit;
            if (bTaken || (Level <= 0 && !Car->bResponding)) { Law::GCar = nullptr; if (!bTaken) Leave(*Car); }
        }
        Law::GTruckDue = bSwatOpen;
        if (bLaw) AfterCall(*World, *PC, *Pawn, Level, Now);
    }
    SwatTrailStep(Pawn);

    Last = Level;
}

bool FPalmPoliceNear::Wreck(const APalmVehicle& W) { return Law::On() && W.IsHidden() && W.ModelId == TEXT("SwatTruck"); }
bool FPalmPoliceNear::CarAlone() { return Law::On() && Law::GCar.IsValid() && Law::GCar->bPatrolUnit; }

bool FPalmPoliceNear::LawOn() { return Law::On(); }
APalmVehicle* FPalmPoliceNear::Unit(bool bTruck) { return !bTruck ? Law::GCar.Get() : GPalmPoliceSwat != 0 ? GPalmPoliceSwatUnit.Get() : nullptr; }
bool FPalmPoliceNear::Knows(const APawn& Him, FVector& Where)
{
    Where = WhereHeIs(Him);
    return !LostHim(Him.GetWorld());
}
bool FPalmPoliceNear::SeenAt(UWorld& World, const APlayerController& PC, const APalmVehicle& V, const FVector& Centre, float Yaw)
{
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmPoliceSeen), false, &V);
    if (const APawn* const Pawn = PC.GetPawn()) Query.AddIgnoredActor(Pawn);
    if (const APalmController* const Palm = Cast<APalmController>(&PC)) if (const AGulfCharacter* const Hero = Palm->GetHero()) Query.AddIgnoredActor(Hero);
    return Seen(World, FView::Of(PC), V, Centre, Yaw, Query);
}

void FPalmPoliceNear::Leave(APalmVehicle& V)
{
    DriveOff(V);
    Law::GLeft[V.ModelId == TEXT("SwatTruck") ? 0 : 1] = &V;
}

void FPalmPoliceNear::DriveOff(APalmVehicle& V)
{
    V.bPatrolUnit = V.bResponding = false; V.Throttle = V.Steering = 0.f; V.RoadWaypoint = FVector::ZeroVector;
    FPalmPoliceCrew::Go(V);
    RoundOver(V);
    V.Route.Reset(); V.NextStop = 0; V.TrafficSpeed = 680.f;
    const FVector Here = V.GetActorLocation(), Fwd = V.GetActorForwardVector();
    const FVector2D Heading(Fwd.X, Fwd.Y);
    double Along = 0., Side = 0.;
    int32 I = ClipPolice::NearestLane(Here, 700., 2600., &Heading, Along, Side);
    if (I < 0) I = ClipPolice::NearestLane(Here, 700., 0., nullptr, Along, Side);
    TArray<int32> Way;
    if (I >= 0 && Law::Round(I, Way))
        for (int32 K = 0; K < Way.Num(); ++K)
        {
            const ClipPolice::FLaneCm A = ClipPolice::Lane(Way[K]), B = ClipPolice::Lane(Way[(K + 1) % Way.Num()]);
            const double Cross = FVector2D::CrossProduct(A.Dir, B.Dir);
            if (FMath::Abs(Cross) < .3) continue;
            const FVector2D P = A.A + A.Dir * (FVector2D::CrossProduct(B.A - A.A, B.Dir) / Cross);
            V.Route.Add(FVector(P.X, P.Y, 0.));
        }
    if (V.Route.Num() < 3) V.Route.Reset();
    V.SetActorTickEnabled(true);
    UE_LOG(LogTemp, Display, TEXT("PALM_LAW leaves unit=%s id=%s lane=%d corners=%d at (%.0f,%.0f) t=%.3f"), *V.GetName(), *V.ModelId, I, V.Route.Num(), Here.X, Here.Y, V.GetWorld()->GetTimeSeconds());
}

void FPalmPoliceNear::AfterCall(UWorld& World, const APlayerController& PC, const APawn& Pawn, int32 Level, double Now)
{
    static double Next = 0.;
    if (Now < Next && Now > Next - 1.) return;
    Next = Now + .5;
    const FView View = FView::Of(PC);
    const FVector Him = Pawn.GetActorLocation();
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmLaw), false);
    Query.AddIgnoredActor(&Pawn);
    for (int32 I = 0; I < 2; ++I)
    {
        APalmVehicle* V = Law::GLeft[I].Get();
        if (!V) continue;
        if (V->Driver || V->IsHidden() || V->bPatrolUnit) { Law::GLeft[I] = nullptr; continue; }
        const FVector From = V->GetActorLocation(), Home = Law::Homes[I] + FVector(0., 0., double(V->GroundOffset));
        if (V->IsBoarding() || V->Walker.IsValid() || FVector::Dist2D(From, Him) < 3000. || FVector::Dist2D(Home, Him) < 3000.) continue;
        FCollisionQueryParams Mine = Query;
        Mine.AddIgnoredActor(V);
        if (Seen(World, View, *V, From, float(V->GetActorRotation().Yaw), Mine) || Seen(World, View, *V, Home, 0.f, Mine)) continue;
        if (World.OverlapBlockingTestByChannel(Home + FVector(0., 0., 12.), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeBox(V->Hull->GetUnscaledBoxExtent()), Mine)) continue;
        V->Route.Reset(); V->NextStop = 0;
        V->SetActorLocationAndRotation(Home, FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);
        V->Road.ResetMotion(); V->Speed = V->VerticalSpeed = V->Throttle = V->Steering = 0.f;
        V->SetActorTickEnabled(false);
        Law::GLeft[I] = nullptr;
        UE_LOG(LogTemp, Display, TEXT("PALM_LAW parked unit=%s id=%s from (%.0f,%.0f) t=%.3f"), *V->GetName(), *V->ModelId, From.X, From.Y, Now);
    }

    if (AGulfCharacter* Hero = Level >= 2 && !Believes(&World) && Cast<APalmController>(&PC) ? Cast<APalmController>(&PC)->GetHero() : nullptr)
        for (const APalmVehicle* U : {GPalmPoliceSwatUnit.Get(), Law::GCar.Get()})
        {
            if (!U || !U->bResponding || U->IsHidden() || FVector::DistSquared(U->GetActorLocation(), Him) > 6200. * 6200. || !Looks(*U, *Hero, Him)) continue;
            FCollisionQueryParams Sight = Query;
            Sight.AddIgnoredActor(Hero);
            for (TActorIterator<APalmVehicle> It(&World); It; ++It) Sight.AddIgnoredActor(*It);
            FHitResult Cover;
            if (!World.LineTraceSingleByChannel(Cover, U->GetActorLocation() + FVector(0., 0., 85.), Him + FVector(0., 0., 32.), ECC_Visibility, Sight)) Hero->WitnessedByPolice();
        }
    if (Level <= 0)
    {
        const APalmVehicle* Old = nullptr;
        bool bTruck = false;
        for (TActorIterator<APalmVehicle> It(&World); It; ++It) if (It->ModelId == TEXT("SwatTruck")) { if (It->IsHidden()) Old = *It; else bTruck = true; }
        const FVector Home = Law::Homes[0] + FVector(0., 0., Old ? double(Old->GroundOffset) : 0.);
        if (Old && !bTruck && FVector::Dist2D(Home, Him) > 3000. && !Seen(World, View, *Old, Home, 0.f, Query)
            && !World.OverlapBlockingTestByChannel(Home + FVector(0., 0., 12.), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeBox(Old->Hull->GetUnscaledBoxExtent()), Query))
        {

            const double Began = FPlatformTime::Seconds();
            FActorSpawnParameters Params;
            Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            APalmVehicle* V = World.SpawnActor<APalmVehicle>(APalmVehicle::StaticClass(), Law::Homes[0], FRotator::ZeroRotator, Params);
            if (V && !V->Configure(TEXT("SwatTruck"))) { V->Destroy(); V = nullptr; }
            if (V) V->SetActorLocation(Law::Homes[0] + FVector(0., 0., double(V->GroundOffset)));
            UE_LOG(LogTemp, Display, TEXT("PALM_LAW new truck unit=%s at (%.0f,%.0f) ms=%.1f t=%.3f"), *GetNameSafe(V), Home.X, Home.Y, (FPlatformTime::Seconds() - Began) * 1000., Now);
        }
    }
    Officers(World, PC, Pawn, Level, Now);
}

void FPalmPoliceNear::Officers(UWorld& World, const APlayerController& PC, const APawn& Pawn, int32 Level, double Now)
{
    struct FMan { TWeakObjectPtr<APalmPed> Man; FVector At; FRotator Turn; };
    static TArray<FMan> Moved;
    static double StoodSince = -1.;
    static TWeakObjectPtr<UWorld> Known;
    if (Known.Get() != &World) { Known = &World; Moved.Reset(); StoodSince = -1.; }
    if (Level < 2 && Moved.Num() == 0) { StoodSince = -1.; return; }
    const FView View = FView::Of(PC);
    if (!View.bOk) return;
    const FVector Him = WhereHeIs(Pawn);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmLawMan), false);
    Query.AddIgnoredActor(&Pawn);
    if (const APalmController* Palm = Cast<APalmController>(&PC)) { if (const AGulfCharacter* Hero = Palm->GetHero()) Query.AddIgnoredActor(Hero); }

    const auto SeesMan = [&](const FVector& P, const APalmPed* Man)
    {
        const FVector To = (P - View.Loc).GetSafeNormal2D(), Side(-To.Y, To.X, 0.);
        FCollisionQueryParams Mine = Query;
        Mine.AddIgnoredActor(Man);
        FCollisionObjectQueryParams What(ECC_WorldStatic);
        What.AddObjectTypesToQuery(ECC_Pawn);
        for (double Z : {-80., 0., 90.}) for (double S : {-40., 0., 40.})
        {
            const FVector Point = P + Side * S + FVector(0., 0., Z);
            if (!View.InPicture(Point)) continue;
            FHitResult Hit;
            if (!World.LineTraceSingleByObjectType(Hit, View.Loc, Point, What, Mine) || Hit.Distance <= 250.f || double(Hit.Distance) > FVector::Dist(View.Loc, Point) - 30.) return true;
        }
        return false;
    };
    const APalmVehicle* HisCar = Cast<APalmVehicle>(&Pawn);

    if (Level <= 0 || (HisCar && HisCar->Road.Velocity.Size2D() > 300.))
    {
        StoodSince = -1.;
        for (int32 I = Moved.Num() - 1; I >= 0; --I)
        {
            APalmPed* Man = Moved[I].Man.Get();
            if (Man && (!Man->IsAvailable() || SeesMan(Man->GetActorLocation(), Man) || SeesMan(Moved[I].At, Man))) continue;
            if (Man) Man->SetActorLocationAndRotation(Moved[I].At, Moved[I].Turn, false, nullptr, ETeleportType::TeleportPhysics);
            Moved.RemoveAt(I);
        }
        return;
    }
    TArray<APalmVehicle*, TInlineAllocator<2>> By;
    for (APalmVehicle* U : {GPalmPoliceSwatUnit.Get(), Law::GCar.Get()})
        if (U && U->bResponding && !U->IsHidden() && FMath::Abs(U->Speed) < 60.f && FVector::Dist2D(U->GetActorLocation(), Him) < 6000.) By.Add(U);
    TArray<APalmVehicle*> Others;
    ChaseOut(Others);
    for (APalmVehicle* const U : Others) if (U->bResponding && FMath::Abs(U->Speed) < 60.f && FVector::Dist2D(U->GetActorLocation(), Him) < 6000.) By.Add(U);
    if (Level < 2 || By.Num() == 0) { StoodSince = -1.; return; }
    if (LostHim(&World) && !(Believes(&World) && !FPalmBelief::Of(World).bDrives)) return;     // nobody comes to a place they do not know. Where he was last on foot they get out and look for him
    if (StoodSince < 0.) StoodSince = Now;
    const APalmVehicle* const Patrol = Law::GCar.Get();
    const bool bCut = Patrol && FPalmPoliceCrew::Cuts(*Patrol);
    if (Now - StoodSince < (bCut ? .2 : 1.)) return;
    // Two officers for two stars, four for more; from four stars on the SWAT men as well.
    int32 Room = (Level >= 3 ? 4 : 2) - FPalmPoliceCrew::Busy();        // and those who are just getting out
    if (Patrol && !Patrol->IsHidden() && Patrol->bResponding && FPalmPoliceCrew::AtWheel(*Patrol)) --Room;       // and whoever stays in the car
    for (TActorIterator<APalmPed> It(&World); It; ++It)
        if (It->GetRole() == EPalmRole::Officer && It->IsAvailable() && (FVector::Dist2D(It->GetActorLocation(), Him) < 4500. || FPalmPoliceCrew::Brought(**It))) --Room;
    // Those who ran after him are behind him still. Whoever sits in the car that has cut him off gets out before him all the same.
    if (bCut) Room = FMath::Max(Room, (Level >= 3 ? 2 : 1) - FPalmPoliceCrew::Left(*Patrol));
    for (TActorIterator<APalmPed> It(&World); It; ++It)
    {
        APalmPed* Man = *It;
        const bool bSwat = Man->GetRole() == EPalmRole::Swat;
        if (!Man->IsOfficer() || !Man->IsAvailable() || Man->IsHidden() || Man->IsAsked() || (bSwat ? Level < 4 : Room <= 0)) continue;
        const FVector From = Man->GetActorLocation();
        if (FVector::Dist2D(From, Him) < 4500. || FPalmPoliceCrew::Brought(*Man) || SeesMan(From, Man)) continue;
        if (!bSwat)
        {
            // Out of the patrol car, before everybody's eyes; who is next follows a moment later.
            bool bOut = false;
            if (bCut && By.Contains(Patrol)) bOut = FPalmPoliceCrew::GetOut(*Law::GCar, *Man, -1.f) || FPalmPoliceCrew::GetOut(*Law::GCar, *Man, 1.f);
            for (APalmVehicle* U : By) bOut = bOut || (!FPalmPoliceCrew::AtWheel(*U) && FPalmPoliceCrew::GetOut(*U, *Man, -1.f)) || FPalmPoliceCrew::GetOut(*U, *Man, 1.f);
            if (bOut)
            {
                if (!Moved.ContainsByPredicate([Man](const FMan& X) { return X.Man.Get() == Man; })) Moved.Add({Man, From, Man->GetActorRotation()});
                return;
            }
            // The truck is there first, as a rule: the officers are still on their way, in the patrol car.
            const APalmVehicle* const Car = Law::GCar.Get();
            if (FPalmPoliceCrew::On() && Car && Car->bResponding && !Car->IsHidden() && FMath::Abs(Car->Speed) >= 60.f && Now - StoodSince < 9. && FVector::DistSquared2D(Car->GetActorLocation(), Him) < FMath::Square(10000.)) continue;
        }
        const UCapsuleComponent* Body = Man->GetCapsuleComponent();
        const float Radius = Body->GetScaledCapsuleRadius(), Half = Body->GetScaledCapsuleHalfHeight();
        const auto Put = [&](FVector P, const TCHAR* Where)
        {
            // Only to a place that is well nearer: whoever is on his way already must not be taken back to the car again and again.
            if (FVector::Dist2D(P, Him) > FVector::Dist2D(From, Him) - 1500.) return false;
            FHitResult Floor, Way;
            P.Z = By[0]->GetActorLocation().Z;
            if (!By[0]->Surface(P, Floor) || FMath::Abs(Floor.ImpactPoint.Z - (By[0]->GetActorLocation().Z - double(By[0]->GroundOffset))) > 60.) return false;
            P.Z = Floor.ImpactPoint.Z + double(Half) + 4.;
            if (SeesMan(P, Man)) return false;
            FCollisionQueryParams Mine = Query;
            Mine.AddIgnoredActor(Man);
            if (World.OverlapBlockingTestByChannel(P, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(Radius + 6.f, Half), Mine)) return false;

            const FVector To = FVector(Him.X, Him.Y, P.Z), Dir = (To - P).GetSafeNormal2D();
            if (World.SweepSingleByChannel(Way, P + FVector(0., 0., 20.), To + FVector(0., 0., 20.), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(Radius, Half - 20.f), Mine)
                && !Cast<APalmVehicle>(Way.GetActor()) && FVector::DotProduct(Way.ImpactNormal, Dir) < -.93 && FVector::Dist2D(Way.ImpactPoint, To) > 200.) return false;
            if (!Moved.ContainsByPredicate([Man](const FMan& X) { return X.Man.Get() == Man; })) Moved.Add({Man, From, Man->GetActorRotation()});
            Man->GetCharacterMovement()->StopMovementImmediately();
            Man->SetActorLocationAndRotation(P, FRotator(0., Dir.Rotation().Yaw, 0.), false, nullptr, ETeleportType::TeleportPhysics);
            UE_LOG(LogTemp, Display, TEXT("PALM_LAW officer=%d %s from (%.0f,%.0f) to (%.0f,%.0f) dist %.0f him (%.0f,%.0f) t=%.3f"), Man->GetRosterIndex(), Where, From.X, From.Y, P.X, P.Y, FVector::Dist2D(P, Him), Him.X, Him.Y, Now);
            return true;
        };
        bool bPut = false;
        for (APalmVehicle* U : By)
        {
            const FVector At = U->GetActorLocation(), F = U->GetActorForwardVector().GetSafeNormal2D(), R(-F.Y, F.X, 0.);
            const double L = U->Dimensions.X * .5, W = U->Dimensions.Y * .5;
            for (double Back : {-L + 60., -L - 70., -L * .4, -L - 300., -L - 700., -L - 1200., -L - 1800.}) for (double S : {W + 50., -W - 50., W * .4, -W * .4})
            {
                if (bPut || (FMath::Abs(S) < W && Back > -L - 60.)) continue;
                bPut = Put(At + F * Back + R * S, TEXT("behind the unit"));
            }
        }
        double Along = 0., Side = 0.;
        const int32 Own = bPut || Now - StoodSince < 3. ? -1 : ClipPolice::NearestLane(Him, 3000., 2600., nullptr, Along, Side);
        if (Own >= 0)
            for (double Aside : {Side, 0., Side * .5}) for (double D : {3000., -3000., 3500., -3500., 4000., -4000., 4400., -4400.})
                if (!bPut) bPut = Put(ClipPolice::LanePoint(Own, Along + D, Aside, 0.), TEXT("up the street"));
        if (bPut && !bSwat) --Room;
    }
}

namespace PalmLaw { FVector Way(const APalmPed& Man, const FVector& Goal); }
FVector PalmLaw::Way(const APalmPed& Man, const FVector& Goal)
{
    const UWorld* World = Man.GetWorld();
    if (!World || !Law::On()) return Goal;
    const APlayerController* PC = World->GetFirstPlayerController();
    const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
    const FVector P = Man.GetActorLocation();
    const double R = Man.GetCapsuleComponent()->GetScaledCapsuleRadius(), Half = Man.GetCapsuleComponent()->GetScaledCapsuleHalfHeight(), Length = FVector::Dist2D(P, Goal);

    const auto Enters = [](const FVector2D& A, const FVector2D& B, const FVector2D& Box)
    {
        double In = 0., Out = 1.;
        for (int32 K = 0; K < 2; ++K)
        {
            const double D = B[K] - A[K];
            if (FMath::Abs(D) < 1.e-6) { if (FMath::Abs(A[K]) >= Box[K]) return -1.; continue; }
            const double T0 = (-Box[K] - A[K]) / D, T1 = (Box[K] - A[K]) / D;
            In = FMath::Max(In, FMath::Min(T0, T1)); Out = FMath::Min(Out, FMath::Max(T0, T1));
        }
        return In < Out ? In : -1.;
    };
    const APalmVehicle* Before = nullptr;
    double First = 900.;
    FVector2D A, B, Box;
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(World))
    {
        if (!Each.IsValid()) continue;
        const APalmVehicle& W = *Each;
        const UBoxComponent* Hull = Cast<UBoxComponent>(W.GetRootComponent());
        const FVector To = P - W.GetActorLocation();
        const bool bRound = W.GetVehicleKind() == EPalmVehicleKind::Car || (&W == Pawn && W.GetVehicleKind() == EPalmVehicleKind::Bike);       // the one he sits on, too
        if (!Hull || !bRound || W.IsHidden() || W.GetSpeedKmh() > 3.6f || To.SizeSquared2D() > 1500. * 1500. || FMath::Abs(To.Z) > 250.) continue;
        const FVector F = W.GetActorForwardVector().GetSafeNormal2D(), Side(-F.Y, F.X, 0.), Its = Hull->GetUnscaledBoxExtent(), There = Goal - W.GetActorLocation();
        const FVector2D A1(FVector::DotProduct(To, F), FVector::DotProduct(To, Side)), B1(FVector::DotProduct(There, F), FVector::DotProduct(There, Side)), Box1(Its.X, Its.Y);
        const double At = Enters(A1, B1, Box1 + FVector2D(R - 6., R - 6.));
        if (FMath::Abs(B1.X) < Box1.X + R - 6. && FMath::Abs(B1.Y) < Box1.Y + R - 6.) continue;
        if (At >= 0. && At * Length < First) { First = At * Length; Before = &W; A = A1; B = B1; Box = Box1; }
    }
    if (!Before) return Goal;
    const FVector F = Before->GetActorForwardVector().GetSafeNormal2D(), Side(-F.Y, F.X, 0.);
    FVector2D Thin = Box + FVector2D(R - 6., R - 6.);
    const FVector2D Wide = Box + FVector2D(R + 28., R + 28.), In(Thin.X - FMath::Abs(A.X), Thin.Y - FMath::Abs(A.Y));
    if (In.X > 0. && In.Y > 0.) { if (In.X < In.Y) Thin.X -= In.X + 1.; else Thin.Y -= In.Y + 1.; }
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmLawWay), false, &Man);
    if (Pawn) Query.AddIgnoredActor(Pawn);
    double Best = 1.e9;
    FVector Out = Goal;
    for (int32 K = 0; K < 4; ++K)
    {
        const FVector2D C(K & 1 ? Wide.X : -Wide.X, K & 2 ? Wide.Y : -Wide.Y), D = C - A;
        if (D.Size() < 45. || Enters(A, C, Thin) >= 0.) continue;
        const double Rest = Enters(C, B, Thin) < 0. ? (B - C).Size()
            : FMath::Min(2. * Wide.X + (B - FVector2D(-C.X, C.Y)).Size(), 2. * Wide.Y + (B - FVector2D(C.X, -C.Y)).Size());
        if (D.Size() + Rest >= Best) continue;
        const FVector Corner = Before->GetActorLocation() + F * C.X + Side * C.Y, Up(0., 0., 20.);
        FHitResult Hit;
        if (World->SweepSingleByChannel(Hit, P + Up, FVector(Corner.X, Corner.Y, P.Z) + Up, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(float(R) - 4.f, float(Half) - 20.f), Query) && !Hit.bStartPenetrating
            && !Cast<ACharacter>(Hit.GetActor())) continue;
        Best = D.Size() + Rest;
        Out = FVector(Corner.X, Corner.Y, Goal.Z) + (F * D.X + Side * D.Y).GetSafeNormal2D() * 130.;
    }
    return Out;
}

bool FPalmPoliceNear::ClipOn(const UObject* WorldContext)
{
    return ClipPolice::Asked() && WorldContext && PalmMap::Of(WorldContext).bLanes;
}

void FPalmPoliceNear::ClipFleet(UWorld* World, TFunctionRef<APalmVehicle*(const TCHAR* Id, float X, float Y, float Base, float Heading)> Make)
{
    if (!World || !ClipPolice::On(World)) return;
    APalmVehicle* Truck = Make(TEXT("SwatTruck"), -5138.5f, -5466.f, -17.6f, 0.f);
    APalmVehicle* Car = Make(TEXT("PoliceCruiser"), -6513.5f, -5472.f, -17.6f, 0.f);
    ChaseFleet(*World);
    UE_LOG(LogTemp, Display, TEXT("PALM_CLIPPOLICE fleet truck=%d at (-5139,-5466) cruiser=%d at (-6514,-5472): parked, no patrol unit until his level rises"), Truck ? 1 : 0, Car ? 1 : 0);
}

bool FPalmPoliceNear::ClipNext(APalmVehicle& V, FVector& Next)
{
    UWorld* World = V.GetWorld();
    if (!ClipPolice::On(World)) return false;
    if (ChaseHas(V))
    {
        // Straight on, as far as the car itself is concerned: Pursuit steers it.
        Next = V.GetActorLocation() + V.GetActorForwardVector().GetSafeNormal2D() * 2000.;
        return true;
    }
    const APlayerController* PC = World->GetFirstPlayerController();
    const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
    const FVector Here = V.GetActorLocation();
    const FVector Him = (Pawn && Pawn != &V) ? WhereHeIs(*Pawn) : V.PoliceTarget;
    const APalmVehicle* His = Cast<APalmVehicle>(Pawn);
    if (His && His != &V && His->Driver && His->IsRoadVehicle())
    {
        Next = ClipPolice::OnCarriageway(Him); Next.Z = Here.Z;
        return true;
    }
    const FVector Fwd = V.GetActorForwardVector();
    if (FPalmPoliceCrew::Slews(V)) { Next = Here + Fwd.GetSafeNormal2D() * 1500.; return true; }
    const FVector2D Heading(Fwd.X, Fwd.Y);
    double Along = 0., Side = 0.;
    int32 I = ClipPolice::NearestLane(Here, 700., 2600., &Heading, Along, Side);
    if (I < 0) I = ClipPolice::NearestLane(Here, 2500., 2600., nullptr, Along, Side);
    if (I < 0 && CVarPolicePark.GetValueOnGameThread() != 0 && (I = ClipPolice::NearestLane(Here, 12000., 2600., nullptr, Along, Side)) >= 0)
    {
        // Off the road altogether, wherever that is: back to it, and not straight at him over whatever stands there.
        Next = ClipPolice::LanePoint(I, FMath::Clamp(Along + 700., 300., FMath::Max(ClipPolice::Lane(I).Len - 300., 300.)), 0., Here.Z);
        return true;
    }
    if (I < 0) { Next = Him; Next.Z = Here.Z; return true; }
    if (double Line = 0.; FPalmPoliceCrew::Passes(V, &Line)) { Next = ClipPolice::LanePoint(I, Along + 2400., Line, Here.Z); return true; }
    const ClipPolice::FLaneCm L = ClipPolice::Lane(I);
    const double HimAlong = FVector2D::DotProduct(FVector2D(Him.X - L.A.X, Him.Y - L.A.Y), L.Dir);
    const double Ahead = HimAlong - Along;
    if (Ahead <= 0.) { Next = Here; return true; }
    // The truck rolls along behind him in the middle of the lane. While the patrol car wants past the two of them it keeps to the kerb: otherwise that one gets by only where nobody comes the other way.
    double Keeps = 0.;
    if (const APalmVehicle* const By = Swat(V) ? FPalmPoliceCrew::Passer() : nullptr)
    {
        double Left = 0., Right = 0.;
        const double Behind = FVector2D::DotProduct(FVector2D(Here - By->GetActorLocation()), L.Dir);
        if (Behind > -700. && Behind < 6000. && ClipPolice::Room(ClipPolice::LanePoint(I, Along, 0., Here.Z), FVector(L.Dir, 0.), V.Hull->GetUnscaledBoxExtent().Y, Left, Right)) Keeps = FMath::Clamp(Right, 0., 115.);
    }
    Next = ClipPolice::LanePoint(I, Along + FMath::Min(Ahead, Keeps > 0. ? 1000. : 1500.), Keeps, Here.Z);
    return true;
}

bool FPalmPoliceNear::LaneAlong(const FVector& Here, const FVector& Heading, FVector& Way)
{
    if (!ClipPolice::GLive) return false;
    const FVector2D Goes(Heading.X, Heading.Y);
    double Along = 0., Side = 0.;
    const int32 I = ClipPolice::NearestLane(Here, 900., 600., &Goes, Along, Side);
    if (I < 0 || FVector2D::DotProduct(ClipPolice::Lane(I).Dir, Goes) < .7) return false;
    Way = FVector(ClipPolice::Lane(I).Dir, 0.);
    return true;
}

double FPalmPoliceNear::LaneLeft(const FVector& Here, const FVector& Way, double* Aside)
{
    const FVector2D Goes(Way.X, Way.Y);
    double Along = 0., Side = 0.;
    const int32 I = ClipPolice::GLive ? ClipPolice::NearestLane(Here, 900., 600., &Goes, Along, Side) : -1;
    if (Aside) *Aside = Side;
    return I < 0 ? -1. : ClipPolice::Lane(I).Len - Along;
}

bool FPalmPoliceNear::KerbRoom(const FVector& Here, const FVector& Way, double Half, double& Left, double& Right)
{
    return ClipPolice::GLive && CVarPolicePark.GetValueOnGameThread() != 0 && ClipPolice::Room(Here, Way, Half, Left, Right);
}

bool FPalmPoliceNear::Rows() { return MayBack() && GPalmPoliceRow != 0; }

bool FPalmPoliceNear::AtRed(const APalmVehicle& W)
{
    if (!ClipPolice::GLive || !PalmBeachTraffic::Active() || FMath::Abs(W.Speed) > 500.f) return false;
    const FVector Here = W.GetActorLocation(), Fwd = W.GetActorForwardVector().GetSafeNormal2D(), Right(-Fwd.Y, Fwd.X, 0.);
    double Nearest = 7000.;
    bool bLights = false;
    for (int32 J = 0; J < PalmMapBeach::JunctionCount; ++J)
    {
        if (PalmBeachTraffic::IsBend(J)) continue;
        const FVector To = PalmBeachTraffic::JunctionCentre(J) - Here;
        const double On = To | Fwd;
        if (On < PalmBeachTraffic::Reach(J) * .7 || On > Nearest || FMath::Abs(To | Right) > 700.) continue;
        Nearest = On;
        bLights = PalmBeachTraffic::HasLights(J);
    }
    return bLights && PalmLights::LightAt(PalmLights::FPlan(), PalmCity::Clock(W.GetWorld()), 0., FVector2D(Fwd)) != PalmLights::ELight::Green;
}

const APalmVehicle* FPalmPoliceNear::BeforeIt(const APalmVehicle& W, const APalmVehicle& Not)
{
    const APlayerController* const PC = W.GetWorld()->GetFirstPlayerController();
    const APawn* const Him = PC ? PC->GetPawn() : nullptr;
    const FVector Here = W.GetActorLocation(), Way = W.GetActorForwardVector().GetSafeNormal2D(), Beside(-Way.Y, Way.X, 0.);
    const APalmVehicle* Best = nullptr;
    double Least = W.Hull->GetUnscaledBoxExtent().X + 700.;
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(W.GetWorld()))
    {
        const APalmVehicle* const X = Each.Get();
        if (!X || X == &W || X == &Not || X == Him || X->Kind != EPalmVehicleKind::Car || X->IsHidden() || FMath::Abs(X->Speed) > 150.f) continue;
        const FVector To = X->GetActorLocation() - Here;
        const double On = To | Way, Gap = On - X->Hull->GetUnscaledBoxExtent().X;
        if (On < 100. || Gap > Least || FMath::Abs(To | Beside) > 160. || FMath::Abs(To.Z) > 250.) continue;
        Least = Gap;
        Best = X;
    }
    return Best;
}

namespace
{
TWeakObjectPtr<const APalmVehicle> GPalmPoliceCareOf;
double GPalmPoliceCareUntil = 0.;
}

void FPalmPoliceNear::TakeCare(const APalmVehicle& V, double Seconds)
{
    GPalmPoliceCareOf = &V;
    GPalmPoliceCareUntil = V.GetWorld()->GetTimeSeconds() + Seconds;
}

float FPalmPoliceNear::Careful(APalmVehicle& V, float Want)
{
    const UWorld* const World = V.GetWorld();
    const double Left = World && GPalmPoliceCareOf.Get() == &V ? GPalmPoliceCareUntil - World->GetTimeSeconds() : 0.;
    if (Left <= 0. || Left > 10.) return Want;
    const FVector Here = V.GetActorLocation(), Fwd = V.GetActorForwardVector().GetSafeNormal2D(), Right(-Fwd.Y, Fwd.X, 0.), Mine = V.Hull->GetUnscaledBoxExtent();
    const APlayerController* const PC = World->GetFirstPlayerController();
    const APawn* const Him = PC ? PC->GetPawn() : nullptr;
    // Those who have green come across there.
    for (int32 J = 0; J < PalmMapBeach::JunctionCount && PalmBeachTraffic::Active(); ++J)
    {
        if (!PalmBeachTraffic::HasLights(J)) continue;
        const FVector To = PalmBeachTraffic::JunctionCentre(J) - Here;
        const double On = To | Fwd, Reach = PalmBeachTraffic::Reach(J);
        if (On > -Reach * .8 && On < Reach + 1200. && FMath::Abs(To | Right) < 1200.) Want = FMath::Min(Want, 750.f);
    }
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(World))
    {
        const APalmVehicle* const W = Each.Get();
        if (!W || W == &V || W == Him || W->Kind != EPalmVehicleKind::Car || W->IsHidden()) continue;
        const FVector To = W->GetActorLocation() - Here, Its = W->Hull->GetUnscaledBoxExtent();
        const double Ahead = To | Fwd, Side = To | Right, Wide = Mine.Y + Its.Y;
        if (FMath::Abs(Ahead) > Mine.X + Its.X + 900. || FMath::Abs(Side) > Wide + 130. || FMath::Abs(To.Z) > 250.) continue;
        Want = FMath::Min(Want, 1300.f);
        if (FMath::Abs(Ahead) > Mine.X + Its.X + 40. || FMath::Abs(Side) < Wide * .5 || FMath::Abs(Side) > Wide + 70. || Side * V.Steering <= 0.) continue;
        // Beside it: straight on until it is past, whatever lies ahead.
        FVector Way = Fwd;
        LaneAlong(Here, Fwd, Way);
        const float Straight = FMath::Clamp(FMath::FindDeltaAngleDegrees(V.GetActorRotation().Yaw, Way.Rotation().Yaw) / 42.f, -1.f, 1.f);
        V.Steering = Straight * Side > 0. ? 0.f : Straight;
    }
    return Want;
}

float FPalmPoliceNear::ClipPathClear(APalmVehicle& V, float Want, bool bCars, float Bend)
{
    if (bCars && !Swat(V)) Wish(V, Want);
    UWorld* World = V.GetWorld();
    if (!ClipPolice::GLive || !World || Want <= 0.f) return Want;
    const APlayerController* PC = World->GetFirstPlayerController();
    const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
    const APalmController* PalmPC = Cast<APalmController>(PC);
    const AGulfCharacter* Hero = PalmPC ? PalmPC->GetHero() : nullptr;
    const FVector Here = V.GetActorLocation(), Fwd = V.GetActorForwardVector().GetSafeNormal2D(), Right(-Fwd.Y, Fwd.X, 0.);
    const FVector Mine = V.Hull->GetUnscaledBoxExtent();
    const float Pace = FMath::Max(0.f, V.Speed), Brake = FMath::Max(V.Road.BrakeDeceleration, 600.f) * .8f * V.Road.StopShare();       // on a wet road it needs longer
    const float Reach = Pace * Pace / (2.f * Brake) + Pace * .3f + 900.f;
    float Out = Want;
    const AActor* What = nullptr;
    for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(World))
    {
        if (!Each.IsValid()) continue;
        const ACharacter& Man = *Each;
        if (&Man == Pawn || &Man == Hero || Man.IsHidden()) continue;
        const FVector To = Man.GetActorLocation() - Here;
        if (FMath::Abs(To.Z) > 250.) continue;
        const float Ahead = float(FVector::DotProduct(To, Fwd)) - float(Mine.X), Along = Ahead + float(Mine.X), Turns = Bend * Along;
        const float Side = float(FVector::DotProduct(To, Right)) - FMath::Clamp(.5f * Turns * Along, -450.f, 450.f);
        if (Ahead <= -60.f || Ahead > Reach || FMath::Abs(Turns) > 1.f) continue;
        const float Secs = FMath::Min(Ahead / FMath::Max(Pace, 300.f), 1.6f);
        const float SideThen = Side + float(FVector::DotProduct(Man.GetVelocity(), Right)) * Secs;
        const float Wide = float(Mine.Y) + 80.f;
        if (Side * SideThen > 0.f && FMath::Min(FMath::Abs(Side), FMath::Abs(SideThen)) > Wide) continue;
        float Limit = FMath::Sqrt(2.f * Brake * FMath::Max(0.f, Ahead - 300.f));
        if (Ahead > 120.f || FMath::Abs(Side) > float(Mine.Y) + 20.f) Limit = FMath::Max(Limit, 110.f);
        if (Limit < Out) { Out = Limit; What = &Man; }
    }
    const APalmVehicle* SlowCar = nullptr;
    const float OutMen = Out;
    if (bCars)
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(World))
    {
        if (!Each.IsValid()) continue;
        const APalmVehicle& W = *Each;

        const bool bOwnTruck = &W == GPalmPoliceSwatUnit.Get();
        if (&W == &V || &W == Pawn || W.Kind != EPalmVehicleKind::Car || (W.IsHidden() && !Wreck(W)) || (bOwnTruck && !Law::On())) continue;
        if (GPalmPoliceSwatPasses.Get() == &W && Swat(V)) continue;
        const FVector To = W.GetActorLocation() - Here;
        const FVector Its = W.Hull->GetUnscaledBoxExtent();
        const float Ahead = float(FVector::DotProduct(To, Fwd)), Side = float(FVector::DotProduct(To, Right)), Room = Ahead - float(Mine.X + Its.X);

        if (Ahead <= 0.f || Room < -120.f || Room > Reach) continue;

        const float SideThen = FMath::Abs(Side) < 1200.f ? Side + float(FVector::DotProduct(W.Road.Velocity, Right)) * 1.f : Side;
        const float Askew = FMath::Abs(float(FVector::DotProduct(W.GetActorForwardVector().GetSafeNormal2D(), Right)));
        const float Wide = float(Mine.Y) + float(Its.Y) * FMath::Sqrt(FMath::Max(0.f, 1.f - Askew * Askew)) + float(Its.X) * Askew + 30.f;
        if (Side * SideThen > 0.f && FMath::Min(FMath::Abs(Side), FMath::Abs(SideThen)) > Wide) continue;

        const float ItsPace = FMath::Max(0.f, float(FVector::DotProduct(W.Road.Velocity, Fwd)));
        const float Limit = FMath::Sqrt(ItsPace * ItsPace + 2.f * Brake * FMath::Max(0.f, Room - 600.f));
        if (Limit < Out) { Out = Limit; What = &W; SlowCar = FMath::Abs(Side) <= Wide && (!bOwnTruck || FPalmPoliceCrew::Passes(V)) ? &W : nullptr; }
    }

    // Past a slow car while it rolls. One that has come to a stand behind it is Round's (PalmPoliceRound.cpp), and as long as that is at it nothing here steers.
    const bool bRows = Rows();
    if (bCars && !Swat(V) && !(bRows && (GoesRound(V) || FPalmPoliceCrew::Stays(V))))
    {
        static TWeakObjectPtr<const APalmVehicle> Passing;
        static TWeakObjectPtr<const APalmVehicle> PassingBy;
        static TWeakObjectPtr<const APalmVehicle> Stood;            // the one before it that stands, and since when
        static double StoodSince = 0., StuckSince = -1., NotUntil = 0.;
        const double Clock = World->GetTimeSeconds();
        if (PassingBy.Get() != &V) { PassingBy = &V; Passing = nullptr; Stood = nullptr; StuckSince = -1.; NotUntil = 0.; }
        const APalmVehicle* Round = Passing.Get();
        if (Round)
        {
            const float Ahead = float(FVector::DotProduct(Round->GetActorLocation() - Here, Fwd));
            if ((Round->IsHidden() && !Wreck(*Round)) || Ahead < -float(Mine.X + Round->Hull->GetUnscaledBoxExtent().X + 200.) || Ahead > 4500.f)
            {
                Round = bRows && Ahead < 0.f && Ahead > -1500.f ? BeforeIt(*Round, V) : nullptr;       // a row is passed in one go
                Passing = Round;
            }
        }
        if (!Round && SlowCar && Out < Want - 150.f)
        {
            const float Room = float(FVector::DotProduct(SlowCar->GetActorLocation() - Here, Fwd)) - float(Mine.X + SlowCar->Hull->GetUnscaledBoxExtent().X);
            const float ItsPace = float(FVector::DotProduct(SlowCar->Road.Velocity, Fwd));
            const FVector2D Heading(Fwd.X, Fwd.Y);
            double Along = 0., Side = 0.;
            const int32 I = ClipPolice::NearestLane(Here, 700., 0., &Heading, Along, Side);
            // Who waits at the light, or has not moved for a second, is passed on the last stretch before the crossing as well: there he would keep it waiting.
            if (Stood.Get() != SlowCar || FMath::Abs(SlowCar->Speed) > 60.f) { Stood = SlowCar; StoodSince = Clock; }
            const bool bStands = bRows && !Wreck(*SlowCar) && (Clock - StoodSince >= 1. || AtRed(*SlowCar));
            // Past those who stand it steers as below, and with that it gets clear of the last one from 3 m at a stand, 5 m at 10 m/s and 7.4 m at 15 m/s. With less than this Round goes back first.
            const bool bRoom = bStands ? Room >= Pace * .5f + 420.f : Room >= Pace * 1.5f + 600.f || Pace <= ItsPace + 300.f;
            if (I >= 0 && (ClipPolice::Lane(I).Len - Along > 6000. || Wreck(*SlowCar) || bStands) && bRoom && Clock >= NotUntil) Round = SlowCar;
        }
        if (Round)
        {
            FVector Way = Fwd, Beside = Right;
            double ToEnd = 1.e9;
            if (Law::On())
            {
                const FVector2D Heading(Fwd.X, Fwd.Y);
                double LaneAlong = 0., LaneSide = 0.;
                const int32 I = ClipPolice::NearestLane(Here, 700., 2600., &Heading, LaneAlong, LaneSide);
                if (I >= 0) { const FVector2D D = ClipPolice::Lane(I).Dir; Way = FVector(D.X, D.Y, 0.); Beside = FVector(-D.Y, D.X, 0.); ToEnd = ClipPolice::Lane(I).Len - LaneAlong; }
            }
            const FVector To = Round->GetActorLocation() - Here;
            const FVector Its = Round->Hull->GetUnscaledBoxExtent();
            const float Ahead = float(FVector::DotProduct(To, Way)), Side = float(FVector::DotProduct(To, Beside));
            float Line = Side - (float(Mine.Y + Its.Y) + 75.f);
            // All who stand in that row, and where it ends.
            const bool bStill = bRows && !Wreck(*Round) && (FMath::Abs(Round->Speed) < 100.f || AtRed(*Round));
            TArray<const APalmVehicle*, TInlineAllocator<8>> Row;
            float End = Ahead + float(Its.X);
            Row.Add(Round);
            if (bStill)
                for (const APalmVehicle* W = BeforeIt(*Round, V); W && Row.Num() < 8 && !Row.Contains(W); W = BeforeIt(*W, V))
                {
                    Row.Add(W);
                    const FVector ToW = W->GetActorLocation() - Here, Box = W->Hull->GetUnscaledBoxExtent();
                    End = FMath::Max(End, float(FVector::DotProduct(ToW, Way) + Box.X));
                    Line = FMath::Min(Line, float(FVector::DotProduct(ToW, Beside) - Mine.Y - Box.Y) - 75.f);
                }
            bool bComes = false;
            for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(World))
            {
                if (bComes || !Each.IsValid()) continue;
                const APalmVehicle& W = *Each;
                if (&W == &V || &W == Round || &W == Pawn || W.Kind != EPalmVehicleKind::Car || W.IsHidden()) continue;
                const FVector ToW = W.GetActorLocation() - Here;
                const float AheadW = float(FVector::DotProduct(ToW, Way)), OffW = float(FVector::DotProduct(ToW, Beside)) - Line;
                const float GoesW = float(FVector::DotProduct(W.Road.Velocity, Way));
                // Beside a row nobody may stand on its way, nor come from as far as it is still beside it then. Who waits on the other side of the crossing is not in its way.
                const float Reaches = !bStill ? Ahead + 3500.f : GoesW < -100.f ? End + 3000.f : End + float(2. * Mine.X + W.Hull->GetUnscaledBoxExtent().X) + 150.f;
                bComes = AheadW > -700.f && AheadW < Reaches && FMath::Abs(OffW) < float(Mine.Y + W.Hull->GetUnscaledBoxExtent().Y) + 25.f
                    && GoesW < FMath::Max(300.f, Pace - 200.f);
            }
            if (bRows && bComes && !bStill && Passing.Get() == Round && !Wreck(*Round) && Ahead > 0.f && float(FVector::DotProduct(Round->Road.Velocity, Way)) > Pace - 100.f)
            {
                // The light has changed: the row drives off, and somebody comes the other way. Back in behind it.
                Passing = nullptr;
                NotUntil = Clock + 1.5;
                TakeCare(V, 2.);
            }
            else if (!bComes || Passing.Get() == Round)
            {
                if (bStill && Passing.Get() != Round && !Row.Contains(Passing.Get()))
                    UE_LOG(LogTemp, Display, TEXT("PALM_POLICEROW passes unit=%s at=(%.0f,%.0f) first=%s row=%d room=%.0f own=%.0f red=%d t=%.2f"), *V.GetName(), Here.X, Here.Y, *Round->GetName(), Row.Num(),
                        Ahead - float(Mine.X + Its.X), Pace, AtRed(*Round) ? 1 : 0, Clock);
                Passing = Round;
                if (bStill)
                {
                    // Over there before its nose is at the last car of the row, and along the row then.
                    const float Room = Ahead - float(Mine.X + Its.X);
                    const float Look = Room > 0.f ? FMath::Clamp(Room * .5f + float(Mine.X) * .8f, 260.f, 700.f + Pace * .6f) : 650.f + Pace * .4f;
                    const float Off = FMath::FindDeltaAngleDegrees(V.GetActorRotation().Yaw, (Way * double(Look) + Beside * double(Line)).Rotation().Yaw);
                    V.Steering = FMath::Clamp(Off / (Pace < 600.f ? 22.f : 42.f), -1.f, 1.f);
                    TakeCare(V, ToEnd < 6000. ? 4. : 1.);
                }
                else
                {
                    const FVector Target = Here + Way * double(Wreck(*Round) ? FMath::Max(Ahead - float(Its.X), 400.f) : FMath::Max(Ahead + 700.f, 900.f)) + Beside * double(Line);
                    V.Steering = FMath::Clamp(FMath::FindDeltaAngleDegrees(V.GetActorRotation().Yaw, (Target - Here).Rotation().Yaw) / 42.f, -1.f, 1.f);
                }
                if (bComes) Out = FMath::Min(Out, FMath::Max(Pace - 300.f, 300.f));
                else if (SlowCar && Row.Contains(SlowCar)) Out = FMath::Min(OutMen, FMath::Max(Out, FMath::Min(Want, 300.f)));
                // It wants to and does not get on: then this is no way, and Round has to look for one.
                if (!bRows || Out < 250.f || FMath::Abs(V.Speed) > 40.f) StuckSince = -1.;
                else if (StuckSince < 0. || Clock < StuckSince) StuckSince = Clock;
                else if (Clock - StuckSince > 1.2)
                {
                    UE_LOG(LogTemp, Display, TEXT("PALM_POLICEROW stuck unit=%s at=(%.0f,%.0f) by=%s t=%.2f"), *V.GetName(), Here.X, Here.Y, *Round->GetName(), Clock);
                    Passing = nullptr;
                    StuckSince = -1.;
                    NotUntil = Clock + 4.;
                }
            }
        }
    }
    if (bCars && bRows && !Swat(V)) Out = Careful(V, Out);
    if (bCars) if (const APalmVehicle* const Stops = Cast<APalmVehicle>(What)) HeldBy(V, Stops);
    if (What)
    {
        static double NextLine = 0.;
        const double Now = World->GetTimeSeconds();
        if (Now >= NextLine || Now < NextLine - 2.)
        {
            NextLine = Now + 1.;
            UE_LOG(LogTemp, Display, TEXT("PALM_CLIPPOLICE path unit=%s id=%s at (%.0f,%.0f) own %.0f want %.0f > %.0f for=%s at (%.0f,%.0f) frame %llu t=%.3f"), *V.GetName(), *V.ModelId, Here.X, Here.Y, V.Speed, Want, Out,
                *What->GetName(), What->GetActorLocation().X, What->GetActorLocation().Y, (unsigned long long)GFrameCounter, Now);
        }
    }
    return Out;
}

void FPalmPoliceNear::Follow(APalmVehicle& V)
{
    const APalmController* PC = Cast<APalmController>(V.GetWorld()->GetFirstPlayerController());
    const AGulfCharacter* Hero = PC ? PC->GetHero() : nullptr;
    const APalmVehicle* His = PC ? Cast<APalmVehicle>(PC->GetPawn()) : nullptr;
    if (Hero && PC->GetPawn() && PC->GetPawn() != &V && Believes(V.GetWorld())) { V.PoliceTarget = WhereHeIs(*PC->GetPawn()); return; }
    if (!Hero || !His || His == &V || !His->Driver || !His->IsRoadVehicle() || Hero->IsDead() || Hero->IsSearching() || Hero->GetWantedLevel() < 2) return;
    V.PoliceTarget = His->GetActorLocation();
}

float FPalmPoliceNear::Pursuit(APalmVehicle& V, const FVector& Next, float Turn, float Old, float Dt)
{
    if (ChaseHas(V)) return ChaseDrive(V);
    const UWorld* World = V.GetWorld();
    const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
    const APalmVehicle* His = PC ? Cast<APalmVehicle>(PC->GetPawn()) : nullptr;

    const APalmVehicle* TruckBefore = GPalmPoliceSwat != 0 ? GPalmPoliceSwatUnit.Get() : nullptr;
    const APawn* HisPawn = PC ? PC->GetPawn() : nullptr;
    if (TruckBefore == &V || !HisPawn || (TruckBefore && !TruckBefore->bResponding)) TruckBefore = nullptr;
    const auto BehindTruck = [&V, TruckBefore, HisPawn](float Wanted)
    {
        if (!TruckBefore) return Wanted;
        const FVector HimAt = WhereHeIs(*HisPawn);
        const float Mine = float(FVector::Dist2D(V.GetActorLocation(), HimAt)), Its = float(FVector::Dist2D(TruckBefore->GetActorLocation(), HimAt));
        return FMath::Min(Wanted, FMath::Max(0.f, FMath::Abs(TruckBefore->Speed) + (Mine - Its - 1100.f) * .9f));
    };
    if (!His || His == &V || !His->Driver || !His->IsRoadVehicle())
    {
        const float Want = ClipPathClear(V, FPalmPoliceCrew::Passes(V) ? 2200.f * FMath::Clamp(1.f - FMath::Abs(Turn) / 110.f, .3f, 1.f) : BehindTruck(Old), !Swat(V));
        return Swat(V) || !HisPawn ? Want : FPalmPoliceCrew::Stand(V, WhereHeIs(*HisPawn), Want);
    }
    if (!Swat(V)) FPalmPoliceCrew::Go(V);
    const FVector Here = V.GetActorLocation(), There = WhereHeIs(*His), Goes = HowHeGoes(*His);
    const bool bLost = LostHim(World) != nullptr;

    const bool bSwat = Swat(V);
    const float HoldMin = bLost ? 0.f : bSwat ? GPalmPoliceSwatHoldMin : GSet.HoldMin, HoldMax = bLost ? 0.f : bSwat ? GPalmPoliceSwatHoldMax : GSet.HoldMax;
    const float Top = FMath::Min(bSwat ? GPalmPoliceSwatTop : GSet.Top, V.Road.TopSpeed);
    const float TurnShare = FMath::Clamp(1.f - FMath::Abs(Turn) / 110.f, .14f, 1.f);
    const float ToNext = float(FVector::Dist2D(Next, Here));
    const float Gap = float(FVector::Dist2D(There, Here));
    const bool bLastLeg = FVector::DistSquared2D(Next, There) < FMath::Square(700.);
    float Want = FMath::Min(Top, ToNext * .82f);
    float HisPace = 0.f;
    if (bLastLeg)
    {

        HisPace = float(FVector::DotProduct(Goes, V.GetActorForwardVector()));
        Want = FMath::Clamp(HisPace + (Gap - (HoldMin + HoldMax) * .5f) * GSet.HoldGain, 0.f, Top);
        if (Gap < HoldMin) Want = FMath::Min(Want, FMath::Max(0.f, HisPace - 400.f));
    }
    else Want = FMath::Min(Want, FMath::Sqrt(2.f * GSet.CornerBrake * V.Road.StopShare() * ToNext + FMath::Square(330.f)));
    Want *= TurnShare;

    if (!bSwat && GPalmPoliceSwat != 0)
    {
        if (const APalmVehicle* Truck = GPalmPoliceSwatUnit.Get())
        {
            const FVector To = Truck->GetActorLocation() - Here, Fwd = V.GetActorForwardVector();
            const float Ahead = float(FVector::DotProduct(To, Fwd)), Side = float(FVector::DotProduct(To, V.GetActorRightVector()));
            const float Room = Ahead - float(V.Hull->GetUnscaledBoxExtent().X + Truck->Hull->GetUnscaledBoxExtent().X);
            if (Ahead > 0.f && Room < 2200.f && FMath::Abs(Side) < 300.f) Want = FMath::Min(Want, FMath::Max(0.f, float(FVector::DotProduct(Truck->Road.Velocity, Fwd)) + (Room - 500.f) * .9f));
        }
    }

    static TSet<TWeakObjectPtr<const APalmVehicle>> Turning;
    const bool bAlone = Law::On() && !bSwat && !GPalmPoliceSwatUnit.IsValid();
    bool bOnTrack = false, bGoesFirst = false;
    if (TruckBefore || bAlone)
    {
        FVector OnTrack;
        float Path = 0.f, Bend = -1.f;
        if (SwatOnTrail(Here, *His, GPalmSwatTrailAt[1], FMath::Clamp(FMath::Abs(V.Speed) * .55f, 600.f, 1300.f), OnTrack, Path, Bend, FMath::Abs(V.Speed)))
        {
            bOnTrack = true;
            OnTrack = SwatOnCarriageway(OnTrack);

            const bool bBehindIt = Law::On() && (Turning.Contains(&V) || FMath::Abs(FMath::FindDeltaAngleDegrees(V.GetActorRotation().Yaw, (OnTrack - Here).Rotation().Yaw)) > 75.);

            if (!bBehindIt)
            {
                const FVector CarFwd = V.GetActorForwardVector(), CarRight = V.GetActorRightVector();
                float ManAhead = 1400.f, ManSide = 0.f;
                bool bMan = false;
                for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(V.GetWorld()))
                {
                    if (!Each.IsValid() || Each.Get() == HisPawn || Each->IsHidden()) continue;
                    const FVector To = Each->GetActorLocation() - Here;
                    const float Ahead = float(FVector::DotProduct(To, CarFwd)), Side = float(FVector::DotProduct(To, CarRight));
                    if (Ahead > 150.f && Ahead < ManAhead && FMath::Abs(Side) < 190.f) { ManAhead = Ahead; ManSide = Side; bMan = true; }
                }
                if (bMan) OnTrack = Here + CarFwd * double(FMath::Max(ManAhead + 300.f, 700.f)) + CarRight * double(ManSide >= 0.f ? ManSide - 270.f : ManSide + 270.f);
            }
            const float MyTurn = FMath::FindDeltaAngleDegrees(V.GetActorRotation().Yaw, (OnTrack - Here).Rotation().Yaw);
            V.Steering = FMath::Clamp(MyTurn / 42.f, -1.f, 1.f);
            const float HisNow = float(Goes.Size2D());
            const bool bFirst = bAlone || (Law::On() && GPalmSwatTruckPath > Path);
            Want = FMath::Clamp(HisNow + (Path - (bFirst ? (HoldMin + HoldMax) * .5f : GPalmSwatTruckPath + 1300.f)) * .9f, 0.f, Top);
            if (bFirst && Path < HoldMin) Want = FMath::Min(Want, FMath::Max(0.f, HisNow - 400.f));
            bGoesFirst = bFirst;
            if (Bend >= 0.f) Want = FMath::Min(Want, FMath::Max(Bend, 450.f) * 1.08f + 80.f);
            Want *= FMath::Clamp(1.f - FMath::Abs(MyTurn) / 110.f, .3f, 1.f);
            if (Law::On() && (FMath::Abs(MyTurn) > 75.f || Turning.Contains(&V))) { bOnTrack = false; Turn = MyTurn; }
        }
    }
    bool bPivot = Turning.Contains(&V);
    if (bPivot && bOnTrack) { bPivot = false; Turning.Remove(&V); }
    if (!bPivot && !bSwat && !bOnTrack && FMath::Abs(Turn) > 75.f && FMath::Abs(V.Speed) < 900.f && Gap > 600.f) { bPivot = true; Turning.Add(&V); }
    if (bPivot && (FMath::Abs(Turn) < 8.f || Gap <= 450.f)) { bPivot = false; Turning.Remove(&V); }
    if (bPivot && Dt > 0.f)
    {
        const float Step = FMath::Sign(Turn) * FMath::Min(FMath::Abs(Turn), GSet.PivotRate * Dt);
        V.AddActorWorldRotation(FRotator(0., double(Step), 0.), false, nullptr, ETeleportType::TeleportPhysics);
        V.Road.Velocity = V.Road.Velocity.RotateAngleAxis(double(Step), FVector::UpVector);
        Want = FMath::Min(Want, 150.f);
    }
    static double NextLine = 0.;
    const double Now = World->GetTimeSeconds();
    if (!bSwat && (Now >= NextLine || Now < NextLine - 2.))
    {
        NextLine = Now + 1.;
        UE_LOG(LogTemp, Display, TEXT("PALM_POLICENEAR chase unit=%s gap %.0f his %.0f own %.0f want %.0f old %.0f leg=%s turn %.0f pivot=%d frame %llu t=%.3f"),
            *V.GetName(), Gap, float(His->Road.Velocity.Size2D()), V.Speed, Want, Old, bOnTrack ? TEXT("track") : bLastLeg ? TEXT("last") : TEXT("corner"), Turn, bPivot ? 1 : 0, (unsigned long long)GFrameCounter, Now);
    }
    return ClipPathClear(V, bSwat || bGoesFirst   ? Want : BehindTruck(Want), !bSwat);
}

bool FPalmPoliceNear::Looks(const APalmVehicle& V, const AGulfCharacter& Hero, const FVector& Target)
{
    if (const UPalmSquad* const Squad = UPalmSquad::Of(V.GetWorld()); Squad && Squad->IsBlind()) return false;
    if (Law::On() && Believes(V.GetWorld())) return false;      // their eyes are in PalmBelief.cpp now, and nobody looks twice
    return !Hero.IsSearching() || !UPalmSquad::SearchOn() || UPalmSquad::InView(V.GetActorLocation(), V.GetActorForwardVector(), Hero, Target, 70.);
}

bool FPalmPoliceNear::Swat(const APalmVehicle& V)
{
    return GPalmPoliceSwat != 0 && GPalmPoliceSwatUnit.Get() == &V;
}

void FPalmPoliceNear::SwatNext(APalmVehicle& V, FVector& Next)
{
    if (ChaseHas(V)) return;
    UWorld* World = V.GetWorld();
    const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
    const APalmVehicle* His = PC ? Cast<APalmVehicle>(PC->GetPawn()) : nullptr;
    const FVector Here = V.GetActorLocation();
    const bool bDrives = His && His != &V && His->Driver && His->IsRoadVehicle();
    const APawn* HisPawn = PC ? PC->GetPawn() : nullptr;
    const APalmController* PalmPC = Cast<APalmController>(PC);
    const AGulfCharacter* HeroMan = PalmPC ? PalmPC->GetHero() : nullptr;

    GPalmPoliceSwatWaitsFor = nullptr; GPalmPoliceSwatPasses = nullptr;
    if (HisPawn && HisPawn != &V && World)
    {
        const FVector Fwd = V.GetActorForwardVector(), Right = V.GetActorRightVector();
        const FVector Mine = V.Hull->GetUnscaledBoxExtent();
        static TWeakObjectPtr<const AActor> Passing;
        const AActor* Slow = nullptr;
        const APalmVehicle* SlowCar = nullptr;
        float SlowAhead = 1.e9f, SlowSide = 0.f;
        FVector SlowAt = FVector::ZeroVector, SlowBox = FVector::ZeroVector;

        const bool bTrackKnown = bDrives && GPalmSwatTrailOf.Get() == His && GPalmSwatTrail.Num() >= 3;
        const float ToHim = float(FVector::Dist2D(WhereHeIs(*HisPawn), Here));
        const auto OnHisTrack = [&](const FVector& At, float Wide)
        {
            const int32 From = FMath::Clamp(GPalmSwatTrailAt[0], 0, GPalmSwatTrail.Num() - 1), To = FMath::Min(SwatTrailEnd(World) - 1, From + 26);
            for (int32 I = From; I <= To; ++I) { if (FVector::DistSquared2D(GPalmSwatTrail[I].At, At) < FMath::Square(double(Wide) + 60.)) return true; }
            return false;
        };
        const auto Consider = [&](const AActor& A, const FVector& At, const FVector& Its, float PaceAlong, const APalmVehicle* Car)
        {
            const FVector To = At - Here;
            const float Ahead = float(FVector::DotProduct(To, Fwd)), Side = float(FVector::DotProduct(To, Right));
            const float Long = float(Mine.X + Its.X), Wide = float(Mine.Y + Its.Y);
            const bool bBeside = Passing.Get() == &A && Ahead < Long + 100.f;
            if (Passing.Get() != &A && Ahead <= 0.f) return;
            if (Passing.Get() != &A && (Ahead > ToHim - 150.f || (bTrackKnown && !OnHisTrack(At, Wide)))) return;
            if (Ahead < -(Long + 150.f) || Ahead > 2200.f || FMath::Abs(Side) > Wide + (bBeside ? 160.f : 25.f)) return;
            if (PaceAlong > FMath::Max(V.Speed - 150.f, 500.f) && !bBeside) return;
            if (Ahead < SlowAhead) { SlowAhead = Ahead; Slow = &A; SlowCar = Car; SlowAt = At; SlowBox = Its; SlowSide = Side; }
        };

        static TWeakObjectPtr<const APalmVehicle> SlowUnit;
        static double SlowUnitSince = 0.;
        const double Clock = World->GetTimeSeconds();
        const bool bHeGetsAway = FVector::DistSquared2D(WhereHeIs(*HisPawn), Here) > FMath::Square(double(GPalmPoliceSwatHoldMax));
        for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(World))
        {
            if (!Each.IsValid()) continue;
            const APalmVehicle& W = *Each;
            if (&W == &V || &W == His || W.Kind != EPalmVehicleKind::Car || (W.IsHidden() && !Wreck(W)  )) continue;
            if (W.bPatrolUnit)
            {
                if (FMath::Abs(W.Speed) >= 600.f) { if (SlowUnit.Get() == &W) SlowUnit = nullptr; if (Passing.Get() != &W) continue; }
                else if (SlowUnit.Get() != &W) { SlowUnit = &W; SlowUnitSince = Clock; if (Passing.Get() != &W) continue; }
                else if (Clock - SlowUnitSince < (bHeGetsAway ? .3 : 1.) && Passing.Get() != &W) continue;
            }
            Consider(W, W.GetActorLocation(), W.Hull->GetUnscaledBoxExtent(), float(FVector::DotProduct(W.Road.Velocity, Fwd)), &W);
        }

        for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(World))
        {
            if (!Each.IsValid()) continue;
            const ACharacter& Man = *Each;
            if (&Man == HisPawn || &Man == HeroMan) continue;
            if (Man.IsHidden() || FVector::DistSquared2D(Man.GetActorLocation(), Here) > FMath::Square(2600.)) continue;
            Consider(Man, Man.GetActorLocation(), FVector(45., 45., 90.), float(FVector::DotProduct(Man.GetVelocity(), Fwd)), nullptr);
        }
        // Only as long as it stays on the road. Where neither side of the other one has room it stops behind him.
        double Left = 0., RightRoom = 0.;
        const bool bKerbs = ClipPolice::GLive && CVarPolicePark.GetValueOnGameThread() != 0;
        const bool bLane = bKerbs && Slow && ClipPolice::Room(Here, Fwd, Mine.Y, Left, RightRoom);
        if (bKerbs && Slow)
        {
            const float Wants = float(Mine.Y + SlowBox.Y) + (SlowCar ? 75.f : 95.f);
            const bool bRight = bLane && SlowSide + Wants <= RightRoom, bLeft = bLane && Wants - SlowSide <= Left;
            if (!bRight && !bLeft)
            {
                static double NextWait = 0.;
                if (Clock >= NextWait || Clock < NextWait - 5.)
                {
                    NextWait = Clock + 3.;
                    UE_LOG(LogTemp, Display, TEXT("PALM_POLICEPARK waits unit=%s at=(%.0f,%.0f) for=%s lane=%d left=%.0f right=%.0f t=%.2f"), *V.GetName(), Here.X, Here.Y, *Slow->GetName(), bLane ? 1 : 0, Left, RightRoom, Clock);
                }
                if (SlowCar) GPalmPoliceSwatWaitsFor = SlowCar;
                Slow = nullptr;
            }
        }
        Passing = Slow;
        if (Slow)
        {
            const float Aside = float(Mine.Y + SlowBox.Y) + (SlowCar ? 75.f : 95.f);

            float Way = (!SlowCar && SlowSide < -20.f) ? 1.f : -1.f;
            if (bKerbs)
            {
                if (SlowCar) Way = -1.f;                // by the left, if there is a choice
                if (Way > 0.f ? SlowSide + Aside > RightRoom : Aside - SlowSide > Left) Way = -Way;
            }
            else if (SlowCar)
            {
                double Axis = 0., Off = 1.e9;
                const bool bAlongX = FMath::Abs(Fwd.X) >= FMath::Abs(Fwd.Y);
                if (bAlongX) { for (double Y : Avenues) { if (FMath::Abs(Here.Y - Y) < Off) { Off = FMath::Abs(Here.Y - Y); Axis = Y; } } }
                else { for (double X : Streets) { if (FMath::Abs(Here.X - X) < Off) { Off = FMath::Abs(Here.X - X); Axis = X; } } }
                const FVector ByLeft = SlowAt - Right * double(Aside), ByRight = SlowAt + Right * double(Aside);
                const double LeftOff = FMath::Abs((bAlongX ? ByLeft.Y : ByLeft.X) - Axis), RightOff = FMath::Abs((bAlongX ? ByRight.Y : ByRight.X) - Axis);
                Way = (Off < 900. && RightOff + 40. < LeftOff) ? 1.f : -1.f;
            }
            const FVector Beside = SlowAt + Right * double(Way * Aside);
            bool bComes = false;
            for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(World))
            {
                if (bComes || !SlowCar || !Each.IsValid()) continue;
                const APalmVehicle& W = *Each;
                if (&W == &V || &W == His || &W == SlowCar || W.Kind != EPalmVehicleKind::Car || W.IsHidden()) continue;
                const FVector To = W.GetActorLocation() - Here;
                const float Ahead = float(FVector::DotProduct(To, Fwd)), Off = float(FVector::DotProduct(W.GetActorLocation() - Beside, Right));
                bComes = Ahead > 0.f && Ahead < SlowAhead + 3500.f && FMath::Abs(Off) < float(Mine.Y + W.Hull->GetUnscaledBoxExtent().Y) + 20.f
                    && float(FVector::DotProduct(W.Road.Velocity, Fwd)) < 300.f;
            }
            if (bComes && SlowAhead > float(Mine.X + SlowBox.X) + 100.f) GPalmPoliceSwatWaitsFor = SlowCar;
            else
            {
                GPalmPoliceSwatPasses = Slow;

                Next = Here + Fwd * double(FMath::Max(SlowAhead + 700.f, 900.f)) + Right * FVector::DotProduct(Beside - Here, Right); Next.Z = Here.Z;
                return;
            }
        }
    }

    if (bDrives)
    {
        FVector OnTrack;
        float Path = 0.f, Bend = -1.f;
        if (SwatOnTrail(Here, *His, GPalmSwatTrailAt[0], FMath::Clamp(FMath::Abs(V.Speed) * .55f, 650.f, 1300.f), OnTrack, Path, Bend, FMath::Abs(V.Speed)))
        {
            Next = SwatOnCarriageway(OnTrack); Next.Z = Here.Z;
            GPalmSwatTruckPath = Path; GPalmSwatTruckBend = Bend; GPalmSwatTruckTrailFrame = GFrameCounter;

            if (World && Bend < 0.f && GPalmPoliceSwatRoom == 1)
            {
                const int32 Crumbs = GPalmSwatTrail.Num();
                const int32 A0 = FMath::Clamp(GPalmSwatTrailAt[0], 0, Crumbs - 1), A1 = FMath::Min(Crumbs - 1, A0 + 5);
                FVector Along = (GPalmSwatTrail[A1].At - GPalmSwatTrail[A0].At).GetSafeNormal2D();
                if (Along.IsNearlyZero()) Along = V.GetActorForwardVector().GetSafeNormal2D();
                const bool bAlongX = FMath::Abs(Along.X) >= FMath::Abs(Along.Y);
                const FVector StreetFwd = bAlongX ? FVector(Along.X >= 0. ? 1. : -1., 0., 0.) : FVector(0., Along.Y >= 0. ? 1. : -1., 0.);
                const FVector StreetRight(-StreetFwd.Y, StreetFwd.X, 0.);
                if (FMath::Abs(FVector::DotProduct(Along, StreetFwd)) > .94 && FVector::DotProduct(V.GetActorForwardVector(), StreetFwd) > .9)
                {
                    const FVector TruckBox = V.Hull->GetUnscaledBoxExtent();
                    const float NextAhead = float(FVector::DotProduct(Next - Here, StreetFwd)), NextSide = float(FVector::DotProduct(Next - Here, StreetRight));
                    float Keep = NextSide;
                    bool bKeeps = false;
                    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(World))
                    {
                        if (!Each.IsValid()) continue;
                        const APalmVehicle& W = *Each;
                        if (&W == &V || &W == His || W.Kind != EPalmVehicleKind::Car || W.IsHidden() || W.bPatrolUnit) continue;
                        if (float(FVector::DotProduct(W.Road.Velocity, StreetFwd)) < 150.f) continue;
                        const FVector To = W.GetActorLocation() - Here;
                        const float Ahead = float(FVector::DotProduct(To, StreetFwd)), Side = float(FVector::DotProduct(To, StreetRight));
                        const FVector Its = W.Hull->GetUnscaledBoxExtent();
                        const float Long = float(TruckBox.X + Its.X), Wide = float(TruckBox.Y + Its.Y);
                        if (FMath::Abs(Side) < Wide - 30.f || FMath::Abs(Side) > Wide + 420.f) continue;
                        const float Closing = FMath::Max(0.f, V.Speed - float(FVector::DotProduct(W.Road.Velocity, StreetFwd)));
                        if (Ahead < -(Long + 200.f) || Ahead > Long + 250.f + Closing * .8f) continue;

                        const float Room = FMath::Max(0.f, FMath::Abs(Side) - (Wide + 75.f));
                        if (Side > 0.f) { if (Keep > Room) { Keep = Room; bKeeps = true; } }
                        else if (Keep < -Room) { Keep = -Room; bKeeps = true; }
                    }
                    if (bKeeps)
                    {
                        Next = Here + StreetFwd * double(FMath::Max(NextAhead, 700.f)) + StreetRight * double(Keep); Next.Z = Here.Z;
                        static double NextKeepLine = 0.;
                        const double KeepNow = World->GetTimeSeconds();
                        if (KeepNow >= NextKeepLine || KeepNow < NextKeepLine - 2.)
                        {
                            NextKeepLine = KeepNow + .5;
                            UE_LOG(LogTemp, Display, TEXT("PALM_POLICESWAT keeps room at (%.0f,%.0f) track side %.0f kept %.0f own %.0f frame %llu t=%.3f"), Here.X, Here.Y, NextSide, Keep, V.Speed, (unsigned long long)GFrameCounter, KeepNow);
                        }
                    }
                }
            }

            return;
        }
        GPalmSwatTruckPath = float(FVector::Dist2D(WhereHeIs(*His), Here));
    }
    if (ClipPolice::GLive) return;
    if (bDrives && FVector::DistSquared2D(Next, His->GetActorLocation()) < FMath::Square(700.))
    {

        Next = His->GetActorLocation(); Next.Z = Here.Z;
        double OffAvenue = 1.e9, OffStreet = 1.e9, AvenueY = 0., StreetX = 0.;
        for (double Y : Avenues) { if (FMath::Abs(Next.Y - Y) < OffAvenue) { OffAvenue = FMath::Abs(Next.Y - Y); AvenueY = Y; } }
        for (double X : Streets) { if (FMath::Abs(Next.X - X) < OffStreet) { OffStreet = FMath::Abs(Next.X - X); StreetX = X; } }
        if (OffAvenue < 700. && OffAvenue <= OffStreet) Next.Y = FMath::Clamp(Next.Y, AvenueY - LaneOff, AvenueY + LaneOff);
        else if (OffStreet < 700.) Next.X = FMath::Clamp(Next.X, StreetX - LaneOff, StreetX + LaneOff);
        return;
    }
    const FVector D = Next - Here;
    if (FMath::Abs(D.X) > (bDrives ? 1200. : 300.) && FMath::Abs(D.Y) < 500.)
    {
        for (double Y : Avenues) { if (FMath::Abs(Next.Y - Y) < 10.) { Next.Y = Y + (D.X > 0. ? LaneOff : -LaneOff); break; } }
        if (!bDrives && FMath::Abs(D.X) > 1500.) Next.X = Here.X + FMath::Sign(D.X) * 1500.;
    }
    else if (FMath::Abs(D.Y) > 1200. && FMath::Abs(D.X) < 500.)
    {
        for (double X : Streets) { if (FMath::Abs(Next.X - X) < 10.) { Next.X = X + (D.Y > 0. ? -LaneOff : LaneOff); break; } }
    }
}

namespace
{
// Somebody stands close before it (Way 1) or close behind it (Way -1).
bool SomebodyThere(const APalmVehicle& V, double Way, const FVector& Mine)
{
    const FVector Here = V.GetActorLocation(), Fwd = V.GetActorForwardVector().GetSafeNormal2D() * Way, Right(-Fwd.Y, Fwd.X, 0.);
    const auto In = [&](const FVector& At, const FVector& Ahead, double Long, double Wide)
    {
        const FVector To = At - Here;
        const double Along = To | Fwd, Turned = FMath::Abs(Ahead | Fwd), Aslant = FMath::Sqrt(FMath::Max(0., 1. - Turned * Turned));
        const double Room = Along - Mine.X - (Long * Turned + Wide * Aslant);
        return Along > 0. && Room > -60. && Room < 170. && FMath::Abs(To | Right) < Mine.Y + 25. + Long * Aslant + Wide * Turned && FMath::Abs(To.Z) < 250.;
    };
    for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(V.GetWorld()))
        if (const ACharacter* const Man = Each.Get(); Man && !Man->IsHidden() && In(Man->GetActorLocation(), Fwd, 40., 40.)) return true;
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(V.GetWorld()))
        if (const APalmVehicle* const W = Each.Get(); W && W != &V && !W->IsHidden() && (W->GetVehicleKind() == EPalmVehicleKind::Car || W->GetVehicleKind() == EPalmVehicleKind::Bike))
        {
            const UBoxComponent* const Box = Cast<UBoxComponent>(W->GetRootComponent());
            const FVector Half = Box ? Box->GetUnscaledBoxExtent() : W->GetHullExtentOld();
            if (In(W->GetActorLocation(), W->GetActorForwardVector().GetSafeNormal2D(), Half.X, Half.Y)) return true;
        }
    return false;
}
}

float FPalmPoliceNear::SwatPace(APalmVehicle& V, const FVector& Next, float Turn, float Want)
{
    if (ChaseHas(V)) return Want;
    UWorld* World = V.GetWorld();
    const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
    const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
    if (!Pawn) return Want;
    const FVector Here = V.GetActorLocation(), Fwd = V.GetActorForwardVector(), Right = V.GetActorRightVector();
    const APalmVehicle* His = Cast<APalmVehicle>(Pawn);
    const bool bDrives = His && His != &V && His->Driver && His->IsRoadVehicle();
    const FVector There = WhereHeIs(*Pawn), Goes = bDrives ? HowHeGoes(*Pawn) : FVector::ZeroVector;
    const float Gap = float(FVector::Dist2D(There, Here));
    const float In = Want;
    const float Angle0 = FMath::Abs(Turn);

    if (!bDrives)
    {
        const float Foot = FMath::Max(0.f, FMath::Max(0.f, float(FVector::DotProduct(HowHeGoes(*Pawn), Fwd))) + (Gap - GPalmPoliceSwatStand) * .82f);
        Want = (Gap > 2500.f && Angle0 < 12.f) ? FMath::Min(Foot, 2200.f) : FMath::Min(Want, Foot);
    }

    const bool bTrack = bDrives && GPalmSwatTruckTrailFrame == GFrameCounter;
    if (bTrack)
    {
        const float HisNow = float(Goes.Size2D());
        Want = FMath::Clamp(HisNow + (GPalmSwatTruckPath - (GPalmPoliceSwatHoldMin + GPalmPoliceSwatHoldMax) * .5f) * .9f, 0.f, V.Road.TopSpeed);
        if (GPalmSwatTruckPath < GPalmPoliceSwatHoldMin) Want = FMath::Min(Want, FMath::Max(0.f, HisNow - 400.f));

        if (GPalmSwatTruckBend >= 0.f) Want = FMath::Min(Want, FMath::Max(GPalmSwatTruckBend, 450.f) * 1.08f + 80.f);
    }
    const float Angle = FMath::Abs(Turn);
    if (Angle > 12.f)
    {
        const float Lock = FMath::DegreesToRadians(FMath::Clamp(Angle / 42.f, 0.f, 1.f) * V.Road.SteeringLock);
        const float Radius = (V.Road.FrontAxle + V.Road.RearAxle) / FMath::Max(FMath::Tan(Lock), .05f);
        Want = FMath::Min(Want, FMath::Sqrt(FMath::Max(bTrack ? FMath::Max(GPalmPoliceSwatSide, 1000.f) : GPalmPoliceSwatSide, 50.f) * Radius));
        if (Angle > 25.f && (bDrives ? Gap > GPalmPoliceSwatHoldMin : Gap > GPalmPoliceSwatStand + 300.f)) Want = FMath::Max(Want, 300.f);
    }

    const double Now = World->GetTimeSeconds();
    static int32 Move = 0, Moves = 0;
    static double MoveEnd = 0., MoveBegan = 0.;
    static float MoveDir = 0.f;
    static TWeakObjectPtr<const APalmVehicle> MoveOf;
    if (MoveOf.Get() != &V) { MoveOf = &V; Move = 0; }
    const bool bRoomToTurn = bDrives ? Gap > 900.f : Gap > GPalmPoliceSwatStand + 300.f;
    if (Move == 0 && Angle > 100.f && FMath::Abs(V.Speed) < 500.f && bRoomToTurn)
    {
        Move = 1; Moves = 0; MoveDir = FMath::Sign(Turn); MoveBegan = Now; MoveEnd = Now + 2.2;
        UE_LOG(LogTemp, Display, TEXT("PALM_POLICESWAT turn begins unit=%s at (%.0f,%.0f) turn %.0f gap %.0f frame %llu t=%.3f"), *V.GetName(), Here.X, Here.Y, Turn, Gap, (unsigned long long)GFrameCounter, Now);
    }
    if (Move != 0)
    {
        if (Angle < 28.f || Moves > 7 || !bRoomToTurn)
        {
            UE_LOG(LogTemp, Display, TEXT("PALM_POLICESWAT turn ends unit=%s at (%.0f,%.0f) turn %.0f moves %d frame %llu t=%.3f"), *V.GetName(), Here.X, Here.Y, Turn, Moves + 1, (unsigned long long)GFrameCounter, Now);
            Move = 0;
        }
        else
        {
            if (Now >= MoveEnd || (Now > MoveBegan + .8 && FMath::Abs(V.Speed) < 35.f)) { Move = 3 - Move; ++Moves; MoveBegan = Now; MoveEnd = Now + 2.; }
            V.Steering = Move == 1 ? MoveDir : -MoveDir;
            Want = Move == 1 ? 380.f : -330.f;
            if (GPalmPoliceMind != 0 && MayBack() && SomebodyThere(V, Move == 1 ? 1. : -1., V.Hull->GetUnscaledBoxExtent())) Want = 0.f;      // once it stands it goes the other way
            // It turns round in the street: its bumpers may hang over the kerb, its wheels stay below.
            const double Reach = 60. + .35 * FMath::Abs(V.Speed);
            if (ClipPolice::GLive && CVarPolicePark.GetValueOnGameThread() != 0 && ClipPolice::OverKerb(Here + Fwd * (Move == 1 ? double(V.Road.FrontAxle) + Reach : -double(V.Road.RearAxle) - Reach))) Want = 0.f;
        }
    }

    if (Move == 0 && bDrives && GPalmPoliceSwatPasses.IsValid() && Angle < 12.f) Want = FMath::Max(Want, FMath::Min(In > 0.f ? 1400.f : 0.f, V.Road.TopSpeed));

    if (Move == 0 && bDrives && GPalmPoliceSwatPasses.IsValid())
    {
        const float HisPace = FMath::Max(float(FVector::DotProduct(Goes, Fwd)), GPalmSwatTrail.Num() >= 3 ? float(Goes.Size2D()) : 0.f);
        float Ceiling = FMath::Max(0.f, HisPace + (Gap - (GPalmPoliceSwatHoldMin + GPalmPoliceSwatHoldMax) * .5f) * .9f);
        if (Gap < GPalmPoliceSwatHoldMin) Ceiling = FMath::Min(Ceiling, FMath::Max(0.f, HisPace - 400.f));
        Want = FMath::Min(Want, Ceiling);
    }

    if (Move == 0) Wish(V, Want);
    const APalmVehicle* Before = nullptr;
    float BeforeRoom = 0.f;
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(World))
    {
        if (Want <= 0.f || !Each.IsValid()) continue;
        const APalmVehicle& W = *Each;
        if (&W == &V || &W == His || W.Kind != EPalmVehicleKind::Car || W.IsHidden()) continue;
        if (bDrives && GPalmPoliceSwatWaitsFor.Get() != &W) continue;
        if (GPalmPoliceSwatPasses.Get() == &W)
        {
            // Past this one, but no faster than it gets out from behind it: at full speed its nose took the corner of whoever stood there.
            const FVector Mine = V.Hull->GetUnscaledBoxExtent(), Its = W.Hull->GetUnscaledBoxExtent(), From = Here + Fwd * Mine.X - W.GetActorLocation();
            const float Room = float((W.GetActorLocation() - Here) | Fwd) - float(Mine.X + Its.X);
            if (!bDrives && CVarPolicePark.GetValueOnGameThread() != 0 && Room > -60.f && Room < 1800.f && FMath::Abs(From | W.GetActorRightVector()) < Mine.Y + Its.Y + 30.)
                Want = FMath::Min(Want, FMath::Max(350.f, float(FVector::DotProduct(W.Road.Velocity, Fwd)) + (Room - 100.f) * 1.3f));
            continue;
        }
        if (UPalmHotelLobby::Around(Here)) continue;
        const FVector To = W.GetActorLocation() - Here;
        const float Ahead = float(FVector::DotProduct(To, Fwd)), Side = float(FVector::DotProduct(To, Right));
        const float Room = Ahead - float(V.Hull->GetUnscaledBoxExtent().X + W.Hull->GetUnscaledBoxExtent().X);
        const float Wide = W.bPatrolUnit ? 300.f : float(V.Hull->GetUnscaledBoxExtent().Y + W.Hull->GetUnscaledBoxExtent().Y) + 10.f;
        if (Ahead <= 0.f || Room > 2200.f || FMath::Abs(Side) > Wide) continue;
        const float Limit = FMath::Max(0.f, float(FVector::DotProduct(W.Road.Velocity, Fwd)) + (Room - 500.f) * .9f);
        if (Limit < Want) { Want = Limit; Before = &W; BeforeRoom = Room; }
    }
    if (Before) HeldBy(V, Before);
    if (Move == 0 && bDrives && Gap > 900.f && UPalmHotelLobby::Around(Here)) Want = FMath::Max(Want, Angle > 30.f ? 1050.f : 1550.f);

    if (Move == 0 && Law::On() && bDrives && Gap > 900.f && V.Speed > 480.f && FVector::DotProduct(There - Here, Fwd) < 0. && FVector::DotProduct(Goes, Fwd) < -300.) Want = 0.f;
    if (Move == 0) Want = ClipPathClear(V, Want, !UPalmHotelLobby::Around(Here));
    static double NextLine = 0.;
    if (Now >= NextLine || Now < NextLine - 2.)
    {
        NextLine = Now + 1.;
        UE_LOG(LogTemp, Display, TEXT("PALM_POLICESWAT chase unit=%s at (%.0f,%.0f) gap %.0f his %.0f own %.0f want %.0f law %.0f turn %.0f drives=%d next (%.0f,%.0f) before=%s room %.0f move=%d round=%s track=%d path %.0f bend %.0f frame %llu t=%.3f"),
            *V.GetName(), Here.X, Here.Y, Gap, bDrives ? float(His->Road.Velocity.Size2D()) : float(Pawn->GetVelocity().Size2D()), V.Speed, Want, In, Turn, bDrives ? 1 : 0, Next.X, Next.Y,
            Before ? *Before->GetName() : TEXT("none"), BeforeRoom, Move, GPalmPoliceSwatPasses.IsValid() ? *GPalmPoliceSwatPasses->GetName() : TEXT("none"), bTrack ? 1 : 0, GPalmSwatTruckPath, GPalmSwatTruckBend, (unsigned long long)GFrameCounter, Now);
    }
    return Want;
}

static const FLinearColor BarTints[2] = {FLinearColor(1.f, .04f, .02f), FLinearColor(.05f, .22f, 1.f)};

namespace
{
const FLinearColor StrobeTints[2] = {FLinearColor(1.f, .025f, .012f), FLinearColor(.03f, .15f, 1.f)};

UStaticMeshComponent* PoliceGlowCard(APalmVehicle& V, USceneComponent* Parent, UStaticMesh* Plane, UMaterialInterface* Material, const FVector& At, const FLinearColor& Tint, TWeakObjectPtr<UMaterialInstanceDynamic>& OutGlow)
{
    UStaticMeshComponent* Card = NewObject<UStaticMeshComponent>(&V, NAME_None, RF_Transient);
    Card->SetMobility(EComponentMobility::Movable);
    Card->SetupAttachment(Parent);
    Card->SetRelativeLocation(At);
    Card->SetUsingAbsoluteRotation(true);
    Card->SetUsingAbsoluteScale(true);
    Card->SetStaticMesh(Plane);
    Card->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Card->SetCastShadow(false);
    Card->SetCanEverAffectNavigation(false);
    Card->bAffectDistanceFieldLighting = false;
    Card->bAffectDynamicIndirectLighting = false;
    Card->SetVisibleInRayTracing(false);
    UMaterialInstanceDynamic* Copy = UMaterialInstanceDynamic::Create(Material, Card);
    Copy->SetVectorParameterValue(TEXT("Tint"), Tint);
    for (int32 I = 0; I < FMath::Max(1, Card->GetNumMaterials()); ++I) Card->SetMaterial(I, Copy);
    Card->SetVisibility(false);
    Card->RegisterComponent();
    OutGlow = Copy;
    return Card;
}

// How bright a lens is when T of its side's turn has gone by, 0 to 1: up at once, a little while bright, out; and the same once more.
float StrobeAt(double T)
{
    if (T < 0. || T >= 1.) return 0.f;
    const double Since = T < .48 ? T : T - .48;
    return Since < .26 ? 1.f : float(FMath::Exp((.26 - Since) / .07));
}

// The cards face the camera and lie along the bar: as wide as a lens and flat, narrower from the side, a little before the bar that they shine from.
void StrobeCards(APalmVehicle& V, FPalmPoliceNear::FBar& Bar, const FVector& Cam, const float (&Shines)[2], float Lamp, float Hazy)
{
    const FVector Along = V.GetActorRightVector();
    for (int32 K = 0; K < 2; ++K)
    {
        UStaticMeshComponent* const Card = Bar.Card[K].Get();
        UStaticMeshComponent* const Haze = Bar.Haze[K].Get();
        const USceneComponent* const Parent = Card ? Card->GetAttachParent() : nullptr;
        if (!Parent) continue;
        const FVector At = Parent->GetComponentTransform().TransformPosition(Bar.Lens[K]), Eye = (Cam - At).GetSafeNormal();
        const double Away = FVector::Dist(Cam, At), Across = FVector::CrossProduct(Eye, Along).Size(), Grows = FMath::Clamp(Away / 3500., 1., 1.9);
        const FRotator Faces = FRotationMatrix::MakeFromZX(Eye.IsNearlyZero() ? FVector::UpVector : Eye, Along).Rotator();
        Card->SetWorldLocationAndRotation(At + Eye * FMath::Min(20., Away * .5), Faces);
        Card->SetWorldScale3D(FVector((.34 + .58 * Across) * Grows, .31 * Grows, 1.));
        if (UMaterialInstanceDynamic* const Glow = Bar.Glow[K].Get()) Glow->SetScalarParameterValue(TEXT("Glow"), Lamp * Shines[K]);
        Card->SetVisibility(true);
        if (!Haze) continue;
        Haze->SetWorldLocationAndRotation(At + Eye * FMath::Min(120., Away * .3), Faces);        // before the bonnet and the windscreen, or they cut it off
        Haze->SetWorldScale3D(FVector(2.7, 1.9, 1.) * FMath::Min(Grows, 1.4));
        if (UMaterialInstanceDynamic* const Glow = Bar.HazeGlow[K].Get()) Glow->SetScalarParameterValue(TEXT("Glow"), Hazy * Shines[K]);
        Haze->SetVisibility(true);
    }
}
}

void FPalmPoliceNear::MakeBar(APalmVehicle& V, FBar& Bar)
{
    Bar.bMade = true;
    UStaticMeshComponent* Siren = nullptr;
    for (UStaticMeshComponent* Extra : V.Extras) { if (Extra && Extra->GetFName() == FName(TEXT("Siren"))) Siren = Extra; }

    const auto Instances = [](UStaticMeshComponent* Piece, const TCHAR* Param, TArray<TWeakObjectPtr<UMaterialInstanceDynamic>>& Out, TArray<float>& Was)
    {
        TMap<UMaterialInterface*, UMaterialInstanceDynamic*> Reuse;
        for (int32 Slot = 0; Piece && Slot < Piece->GetNumMaterials(); ++Slot)
        {
            UMaterialInterface* Original = Piece->GetMaterial(Slot);
            float Own = 0.f;
            if (!Original || !Original->GetScalarParameterValue(FHashedMaterialParameterInfo(FName(Param)), Own)) continue;
            UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(Original);
            // A copy that is there already shows what somebody has set in it since. What it was to begin with is in the material it was made from.
            if (MID && MID->Parent && GPalmPoliceLens != 0) MID->Parent->GetScalarParameterValue(FHashedMaterialParameterInfo(FName(Param)), Own);
            if (!MID)
            {
                if (UMaterialInstanceDynamic** Found = Reuse.Find(Original)) MID = *Found;
                else { MID = UMaterialInstanceDynamic::Create(Original, Piece); Reuse.Add(Original, MID); }
                Piece->SetMaterial(Slot, MID);
            }
            bool bHave = false;
            for (const TWeakObjectPtr<UMaterialInstanceDynamic>& Known : Out) bHave |= Known.Get() == MID;
            if (!bHave) { Out.Add(MID); Was.Add(Own); }
        }
    };
    Instances(Siren, TEXT("On"), Bar.Siren, Bar.SirenWas);
    Instances(V.Body.Get(), TEXT("Lights"), Bar.Head, Bar.HeadWas);

    FVector Ends[2];
    USceneComponent* Parent = V.ModelRoot.Get();
    if (Siren && Siren->GetStaticMesh())
    {

        const FBoxSphereBounds B = Siren->GetStaticMesh()->GetBounds();
        const bool bAcrossY = B.BoxExtent.Y >= B.BoxExtent.X;
        const FVector Half = bAcrossY ? FVector(0., B.BoxExtent.Y * .55, 0.) : FVector(B.BoxExtent.X * .55, 0., 0.);
        const FVector Top = B.Origin + FVector(0., 0., B.BoxExtent.Z * .35);
        Ends[0] = Top + Half; Ends[1] = Top - Half;
        Parent = Siren;
        Bar.What = FString::Printf(TEXT("pack-siren box (%.0f,%.0f,%.0f)+-(%.0f,%.0f,%.0f)"), B.Origin.X, B.Origin.Y, B.Origin.Z, B.BoxExtent.X, B.BoxExtent.Y, B.BoxExtent.Z);
    }
    else
    {

        const double Side = double(V.Dimensions.Y) * .28, Roof = double(V.Dimensions.Z) + 8.;
        Ends[0] = FVector(-10., -Side, Roof); Ends[1] = FVector(-10., Side, Roof);
        Bar.What = TEXT("no-pack-siren roof-sides");
    }
    if (GSet.RedLeft == 0) Swap(Ends[0], Ends[1]);
    // The truck wears a bar of its own above its windscreen, red on the left: there, and not at the edges of the roof.
    const bool bTruck = !Siren && V.ModelId == TEXT("SwatTruck");
    for (int32 K = 0; K < 2; ++K) { Bar.Ends[K] = Ends[K]; Bar.Lens[K] = bTruck ? FVector(69., K == 0 ? -31. : 31., 254.) : Ends[K]; }
    // No two of them in step, and none for long.
    const double Which = double(GPalmPoliceNearBars.Num());
    Bar.Shift = float(FMath::Frac(Which * .618));
    Bar.Rate = .95f + .1f * float(FMath::Frac(Which * .382));

    UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
    UMaterialInterface* GlowMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/BlastFx/Materials/M_PalmGlow.M_PalmGlow"));
    if (GlowMaterial) GlowMaterial->GetScalarParameterValue(FHashedMaterialParameterInfo(FName(TEXT("Glow"))), Bar.GlowOwn);
    for (int32 K = 0; K < 2; ++K)
    {
        if (Plane && GlowMaterial)
        {
            Bar.Card[K] = PoliceGlowCard(V, Parent, Plane, GlowMaterial, Ends[K], BarTints[K], Bar.Glow[K]);
            if (GPalmPoliceStrobe != 0) Bar.Haze[K] = PoliceGlowCard(V, Parent, Plane, GlowMaterial, Bar.Lens[K], StrobeTints[K] * 12.f, Bar.HazeGlow[K]);
        }
        UPointLightComponent* Light = NewObject<UPointLightComponent>(&V, NAME_None, RF_Transient);
        Light->SetMobility(EComponentMobility::Movable);
        Light->SetupAttachment(Parent);
        Light->SetRelativeLocation(Ends[K] + FVector(0., 0., 30.));
        Light->SetIntensityUnits(ELightUnits::Candelas);
        Light->SetUseInverseSquaredFalloff(true);
        Light->SetAttenuationRadius(GSet.LightRadius);
        Light->SetSourceRadius(12.f);
        Light->SetLightColor(BarTints[K]);
        Light->SetCastShadows(false);
        Light->SetCastRaytracedShadows(ECastRayTracedShadow::Disabled);
        Light->SetVolumetricScatteringIntensity(0.f);
        Light->SetIntensity(0.f);
        Light->SetVisibility(false);
        Light->RegisterComponent();
        Bar.Light[K] = Light;
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_POLICENEAR bar made unit=%s id=%s body=%s what=%s bar_materials=%d (scalar On, own %.2f) lamp_materials=%d (scalar Lights, own %.2f) cards=%d glow_own %.2f red_left=%d"),
        *V.GetName(), *V.ModelId, *V.GetBodyKey(), *Bar.What, Bar.Siren.Num(), Bar.SirenWas.Num() ? Bar.SirenWas[0] : -1.f, Bar.Head.Num(), Bar.HeadWas.Num() ? Bar.HeadWas[0] : -1.f,
        (Bar.Card[0].IsValid() ? 1 : 0) + (Bar.Card[1].IsValid() ? 1 : 0), Bar.GlowOwn, GSet.RedLeft);
    UE_LOG(LogTemp, Display, TEXT("PALM_POLICENEAR strobe unit=%s on=%d own_bar=%d haze=%d shift=%.2f rate=%.3f"), *V.GetName(), GPalmPoliceStrobe, bTruck ? 1 : 0, (Bar.Haze[0].IsValid() ? 1 : 0) + (Bar.Haze[1].IsValid() ? 1 : 0), Bar.Shift, Bar.Rate);
}

// It will not run over its own people, and crawled along behind one who ran in the middle of the road as fast as a man goes with his gun up.
bool FPalmPoliceNear::ComesUpon(const ACharacter& Man, const FVector& Goal, FVector& Aside)
{
    const FVector Here = Man.GetActorLocation();
    for (const auto& [Car, Bar] : GPalmPoliceNearBars)
    {
        const APalmVehicle* const V = Car.Get();
        if (!V || !Bar.bLit || V->IsHidden()) continue;
        const bool bRolls = V->Speed >= 60.f;
        if (!bRolls && Wished(*V) < 200.f) continue;            // it stands there because it means to
        const FVector From = V->GetActorLocation(), To = Here - From, Fwd = V->GetActorForwardVector().GetSafeNormal2D(), Right(-Fwd.Y, Fwd.X, 0.), Mine = V->Hull->GetUnscaledBoxExtent();
        const double Ahead = (To | Fwd) - Mine.X, Side = To | Right, Clear = Mine.Y + 130.;
        if (FMath::Abs(To.Z) > 250. || Ahead < (bRolls ? -2. * Mine.X : -60.) || Ahead > (bRolls ? 2600. : 700.) || FMath::Abs(Side) > (bRolls ? Clear + 120. : Mine.Y + 85.)) continue;
        const double GoalSide = (Goal - From) | Right, Hand = (FMath::Abs(Side) > 40. ? Side : GoalSide) < 0. ? -1. : 1.;
        const double Secs = bRolls ? Ahead / FMath::Max(double(V->Speed), 150.) : 0.;
        const bool bBeside = Side * Hand > Clear - 10.;
        if (Secs > (bBeside ? 2.5 : 4.) || (bBeside && GoalSide * Hand > Clear)) continue;      // he is over before it comes, or keeps clear of it anyway
        Aside = bBeside ? Here : Here + Fwd * ((Goal - Here | Fwd) > 100. ? 200. : 0.) + Right * (Hand * Clear - Side);
        return true;
    }
    return false;
}

// The siren goes with the lit bar. The cars are asked from here and not in their own tick: one that is blown up stops ticking with its bar lit.
void FPalmPoliceNear::Sirens()
{
    for (auto& [Car, Bar] : GPalmPoliceNearBars)
    {
        APalmVehicle* V = Car.Get();
        // It has come to where he is: one hears what the officers shout.
        const UWorld* const World = V ? V->GetWorld() : nullptr;
        const APlayerController* const His = World ? World->GetFirstPlayerController() : nullptr;
        const APawn* const Him = His ? His->GetPawn() : nullptr;
        const double Now = World ? World->GetTimeSeconds() : 0.;
        const bool bStands = GPalmPoliceHush != 0 && V && Bar.bLit && FMath::Abs(V->Speed) < 40.f && Him && !Him->IsA<APalmVehicle>() && FVector::DistSquared2D(Him->GetActorLocation(), V->GetActorLocation()) < FMath::Square(5000.);
        if (!bStands || Now < Bar.StoodSince) Bar.StoodSince = -1.;
        else if (Bar.StoodSince < 0.) Bar.StoodSince = Now;
        const bool bWails = V && Bar.bLit && !V->IsHidden() && !(bStands && Now - Bar.StoodSince > 2.5) && ChaseShows(*V, true);
        if (!V || bWails == Bar.bWails) continue;
        Bar.bWails = bWails;
        if (!Bar.Wail.IsValid()) Bar.Wail = UPalmSound::Loop(V->Hull, TEXT("police_siren_loop"));
        UAudioComponent* Wail = Bar.Wail.Get();
        if (Wail && bWails)
        {
            // Two cars must not wail in step.
            Wail->SetPitchMultiplier(FMath::FRandRange(.97f, 1.03f));
            Wail->FadeIn(.25f, .35f, FMath::FRandRange(0.f, 3.5f));
        }
        else if (Wail) Wail->FadeOut(.8f, 0.f);
        const APlayerController* PC = V->GetWorld()->GetFirstPlayerController();
        const FVector Ear = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : V->GetActorLocation();
        UE_LOG(LogTemp, Display, TEXT("PALM_SIREN on=%d sound=%d unit=%s id=%s away=%.0f t=%.3f"), bWails ? 1 : 0, Wail ? 1 : 0, *V->GetName(), *V->ModelId,
            FVector::Dist(Ear, V->GetActorLocation()), V->GetWorld()->GetTimeSeconds());
    }
}

void FPalmPoliceNear::Lights(APalmVehicle& V)
{
    if (V.Kind != EPalmVehicleKind::Car) return;
    const bool bLit = (V.bPatrolUnit && V.bResponding && !V.Driver) || (GPalmPoliceNearBarTest != 0 && V.ModelId == TEXT("PoliceCruiser"));
    FBar* Bar = GPalmPoliceNearBars.Find(&V);
    if (!bLit && (!Bar || !Bar->bLit)) return;
    UWorld* World = V.GetWorld();
    if (!World) return;
    if (!Bar) Bar = &GPalmPoliceNearBars.Add(&V);
    if (!Bar->bMade) MakeBar(V, *Bar);
    const double Now = World->GetTimeSeconds();

    const int32 Phase = bLit ? (FMath::FloorToInt(Now * double(GSet.FlashHz) * 2.) & 1) : -1;
    const bool bStrobe = GPalmPoliceStrobe != 0;
    // From dusk on the bar's own two lamps light walls and people, and all of it goes a little slower: what is seen on a whole wall is a flicker long before it is one at a lens.
    const float Throws = bStrobe ? FPalmPoliceWash::Night(World) : 0.f;
    const double Turns = Now * double(GSet.FlashHz * Bar->Rate * (Throws > 0.f ? .7f : 1.f)) + double(Bar->Shift);
    float Shines[2] = {0.f, 0.f};
    if (bStrobe && bLit)
    {
        const double Turn = FMath::Frac(Turns) * 2.;
        for (int32 K = 0; K < 2; ++K) Shines[K] = Throws > 0.f ? FPalmPoliceWash::Beat(Turns, K) : StrobeAt(Turn - K);
    }
    if (bStrobe != Bar->bStrobe)
    {
        Bar->bStrobe = bStrobe;
        for (int32 K = 0; K < 2; ++K)
        {
            if (UStaticMeshComponent* const Card = Bar->Card[K].Get()) Card->SetRelativeLocation(bStrobe ? Bar->Lens[K] : Bar->Ends[K]);
            if (UPointLightComponent* const Light = Bar->Light[K].Get()) Light->SetRelativeLocation((bStrobe ? Bar->Lens[K] : Bar->Ends[K]) + FVector(0., 0., 30.));
        }
    }
    const APalmController* PC = Cast<APalmController>(World->GetFirstPlayerController());
    const int32 Day = FMath::Clamp(PC ? PC->GetLightPhase() : 1, 0, 2);

    float HourLamp = GSet.Lamp[Day], HourLight = GSet.Light[Day], HourBar = GSet.Bar[Day], HourHead = GSet.Head[Day];
    // Where the sky has hours of its own, those count and not the key for the time of day.
    const bool bHours = GPalmPoliceDim != 0 && PalmCity::Now(World).bWeather;
    const float Dark = bHours ? FMath::Clamp(float(PalmCity::Dark(World)), 0.f, 1.f) : 0.f;
    if (ClipPolice::GLive)
    {
        // Shares of the night's numbers, chosen for the beach in the evening. Later the lamps of the signals and of the other cars burn lower too; the light on the street is what the night is for.
        const float Low = FMath::Lerp(1.f, FMath::Clamp(GPalmPoliceNightShare, 0.f, 1.f), Dark);
        // The two cards at the bar burn much lower, by day and at dusk lower still: in front of a bright sky more of it is only a wider white ball, and a tail lamp glows with 4 and looks right.
        HourLamp = GSet.Lamp[2] * ClipPolice::GGlow * (GPalmPoliceDim != 0 ? FMath::Lerp(.1f, .15f, FMath::Min(Dark / .6f, 1.f)) : 1.f); HourLight = GSet.Light[2] * ClipPolice::GLight; HourBar = GSet.Bar[2] * Low; HourHead = GSet.Head[2] * ClipPolice::GHead * Low;
    }
    else if (bHours)
    {
        // From dusk to night they fall to a seventh, or to a fortieth: by ratio, or half way there it would all still be as at dusk.
        const auto Between = [Day, Dark](const float (&Of)[3])
        {
            const float From = FMath::Max(Of[FMath::Min(Day, 1)], .001f);
            return From * FMath::Pow(FMath::Max(Of[2], .001f) / From, Dark);
        };
        HourLamp = Between(GSet.Lamp); HourLight = Between(GSet.Light); HourBar = Between(GSet.Bar); HourHead = Between(GSet.Head);
    }

    const bool bNight = GPalmPoliceLens != 0 && PalmCity::Dark(World) >= .5;
    if (bLit && !Bar->bLit)
    {
        // At night the car's own lamps burn (PalmMapBeachCarLamps.cpp), and nobody lights them again when the bar goes off.
        Bar->HeadThen.Reset();
        for (int32 I = 0; bNight && I < Bar->Head.Num(); ++I)
        {
            float Shows = Bar->HeadWas[I];
            if (const UMaterialInstanceDynamic* const M = Bar->Head[I].Get()) M->GetScalarParameterValue(FHashedMaterialParameterInfo(FName(TEXT("Lights"))), Shows);
            Bar->HeadThen.Add(Shows);
        }
    }
    // The material of the bar burns sixty times as strong as this number, both lenses in a time of their own: at night they were one white ball, and out of step with the walls.
    // Then it is no more than coloured plastic, and the cards before it do the flashing.
    if (Throws > 0.f) HourBar *= FMath::Pow(.002f, Throws);
    // Its headlamps burned three times as strong as anybody else's, and what they blur into lay over the whole front of a car that comes towards him: no car was seen, only a white ball.
    // From sixty metres on they stay as they were, for there they would be two weak points. That is as far off as it looks in the player's own lens: a long one brings it near.
    if (Throws > 0.f)
    {
        PalmViews::FPicture Seen[2];
        double Off = 100000.;
        for (int32 I = PalmViews::Of(*World, Seen); I-- > 0;) Off = FMath::Min(Off, FVector::Dist(Seen[I].At, V.GetActorLocation()) * FMath::Tan(Seen[I].Half) / .8);
        HourHead = FMath::Lerp(HourHead, FMath::Min(HourHead * .45f, 1.6f), FMath::Min(Throws, 1.f) * (1.f - FMath::SmoothStep(3000.f, 6000.f, float(Off))));
    }
    for (int32 I = 0; I < Bar->Siren.Num(); ++I) { if (UMaterialInstanceDynamic* M = Bar->Siren[I].Get()) M->SetScalarParameterValue(TEXT("On"), bLit ? HourBar * GPalmPoliceNearBar * (bStrobe ? .4f + .6f * FMath::Max(Shines[0], Shines[1]) : 1.f) : Bar->SirenWas[I]); }
    for (int32 I = 0; I < Bar->Head.Num(); ++I) { if (UMaterialInstanceDynamic* M = Bar->Head[I].Get()) M->SetScalarParameterValue(TEXT("Lights"), bLit ? HourHead * GPalmPoliceNearHead : bNight && Bar->HeadThen.IsValidIndex(I) ? Bar->HeadThen[I] : Bar->HeadWas[I]); }
    const FVector Cam = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : V.GetActorLocation() + FVector(0., 0., 1000.);
    // The material has a white heart of its own that goes by Glow alone: much tint and little glow, or red and blue are both a white ball.
    const float Deep = GPalmPoliceDim != 0 ? 12.f : 1.f;
    const float Worn = Throws > 0.f ? -40.f : bStrobe ? -12.f : Deep;       // less than nothing: the tints of the flashes
    for (int32 K = 0; K < 2 && Bar->Deep != Worn; ++K) if (UMaterialInstanceDynamic* const Glow = Bar->Glow[K].Get()) Glow->SetVectorParameterValue(TEXT("Tint"), bStrobe ? StrobeTints[K] * -Worn : BarTints[K] * Deep);
    Bar->Deep = Worn;
    const bool bThrows = ChaseShows(V, false);       // of many cars only the nearest ones throw light on the street
    const UPointLightComponent* const First = Bar->Light[0].Get();
    if (Bar->bThrows != (Throws > 0.f))
    {
        Bar->bThrows = Throws > 0.f;
        FPalmPoliceWash::Shine(V, nullptr, FVector::ZeroVector, false, 0.);
        for (int32 K = 0; K < 2; ++K)
            if (UPointLightComponent* const Light = Bar->Light[K].Get())
            {
                FPalmPoliceWash::Dress(*Light, K, Bar->bThrows, GSet.LightRadius, BarTints[K]);
                Light->SetRelativeLocation((bStrobe ? Bar->Lens[K] : Bar->Ends[K]) + FVector(0., 0., 30.));
            }
    }
    if (Bar->bThrows) FPalmPoliceWash::Throw(V, Bar->Light, Bar->Lens, Shines, bLit && bThrows, Turns, V.GetActorLocation().Z - double(V.GroundOffset));
    else FPalmPoliceWash::Shine(V, First ? First->GetAttachParent() : nullptr, (Bar->Lens[0] + Bar->Lens[1]) * .5, bLit && bThrows, Turns);
    if (bStrobe && bLit)
    {
        // What is white about a glow is its own and goes by its strength alone: three times the tint and a third of the strength is the same red without the white.
        const float Lamp = Bar->GlowOwn * HourLamp * GPalmPoliceNearLamp / 12.f;
        StrobeCards(V, *Bar, PalmViews::EyeOn(*World, V.GetActorLocation() + FVector(0., 0., 150.), Cam), Shines, Throws > 0.f ? Lamp * .25f : Lamp, .05f * (Throws > 0.f ? FMath::Sqrt(Lamp) * (1.1f + 1.4f * PalmCity::Now(World).Rain) : Lamp));      // at dusk the lens is four times as strong as at night, and its halo must not be a ball for that
    }
    for (int32 K = 0; K < 2; ++K)
    {
        if (UStaticMeshComponent* const Haze = Bar->Haze[K].Get(); Haze && !(bStrobe && bLit)) Haze->SetVisibility(false);
        if (bStrobe && bLit)
        {
            // Half of the time it is dark, so it is brighter while it shines.
            if (UPointLightComponent* const Light = Bar->Light[K].Get(); Light && !Bar->bThrows)
            {
                Light->SetVisibility(bThrows);
                if (bThrows) Light->SetIntensity(HourLight * GPalmPoliceNearLight * 1.4f * Shines[K]);
            }
            continue;
        }
        const bool bOn = Phase == K;
        if (UStaticMeshComponent* Card = Bar->Card[K].Get())
        {
            Card->SetVisibility(bOn);
            if (bOn)
            {

                const FVector At = Card->GetComponentLocation();
                const float Away = float(FVector::Dist(Cam, At));
                const float Size = GSet.LampSize * (GPalmPoliceDim != 0 ? .72f : 1.f) * FMath::Clamp(Away / FMath::Max(GSet.LampFar, 1.f), 1.f, FMath::Max(GSet.LampGrow, 1.f));
                Card->SetWorldScale3D(FVector(Size / 100.f));
                Card->SetWorldRotation(FRotationMatrix::MakeFromZ(Cam - At).Rotator());
                if (UMaterialInstanceDynamic* Glow = Bar->Glow[K].Get()) Glow->SetScalarParameterValue(TEXT("Glow"), Bar->GlowOwn * HourLamp * GPalmPoliceNearLamp / Deep);
            }
        }
        if (UPointLightComponent* Light = Bar->Light[K].Get())
        {
            Light->SetVisibility(bOn && bThrows);
            if (bOn && bThrows) Light->SetIntensity(HourLight * GPalmPoliceNearLight);
        }
    }
    if (bLit != Bar->bLit)
        UE_LOG(LogTemp, Display, TEXT("PALM_POLICENEAR bar unit=%s lit=%d day_phase=%d dark=%.2f bar_on %.1f lamps_on %.1f glow %.0f candelas %.0f frame %llu t=%.3f"), *V.GetName(), bLit ? 1 : 0, Day, float(PalmCity::Dark(World)),
            HourBar * GPalmPoliceNearBar, HourHead * GPalmPoliceNearHead, Bar->GlowOwn * HourLamp * GPalmPoliceNearLamp, HourLight * GPalmPoliceNearLight, (unsigned long long)GFrameCounter, Now);
    Bar->bLit = bLit; Bar->Phase = Phase;
}
