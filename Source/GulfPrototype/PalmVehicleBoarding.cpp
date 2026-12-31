#include "PalmVehicle.h"
#include "PalmCrashFx.h"
#include "PalmVehicleCabin.h"
#include "PalmVehicleBoardingNewB.h"
#include "PalmDriverFit.h"
#include "PalmGuest.h"
#include "GulfCharacter.h"
#include "PalmHotelLobby.h"
#include "PalmMotion.h"
#include "PalmText.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/SpringArmComponent.h"
#include "Engine/StaticMesh.h"
#include "HAL/IConsoleManager.h"

#include "PalmPed.h"
#include "Engine/OverlapResult.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/DelayedAutoRegister.h"
#include "Misc/Parse.h"

static float GPalmBoardViewDeg = 54.f;
static FAutoConsoleVariableRef CVarPalmBoardViewDeg(TEXT("palm.Board.ViewDeg"), GPalmBoardViewDeg,
    TEXT("Degrees between the car's axis and the view while the player gets in by the new boarding (palm.Board.New 2). 54: today's view (default). 0 to 54. Start switch -PalmBoardView=<degrees>."));
static TWeakObjectPtr<const APalmVehicle> GPalmBoardViewCar;
static float PalmBoardViewDeg(const APalmVehicle* Car) { return GPalmBoardViewCar.Get() == Car ? FMath::Clamp(GPalmBoardViewDeg, 0.f, 54.f) : 54.f; }
static FDelayedAutoRegisterHelper GPalmBoardViewStart(EDelayedRegisterRunPhase::EndOfEngineInit, []
{
    float Value = 54.f;
    const bool bLine = FParse::Value(FCommandLine::Get(), TEXT("-PalmBoardView="), Value);
    if (bLine) CVarPalmBoardViewDeg->Set(FMath::Clamp(Value, 0.f, 54.f), ECVF_SetByCommandline);
    UE_LOG(LogTemp, Display, TEXT("PALM_BOARDVIEW deg=%.1f from=%s"), GPalmBoardViewDeg, bLine ? TEXT("command-line") : TEXT("default"));
});

static int32 GPalmBoardWalk = 0;
static FAutoConsoleVariableRef CVarPalmBoardWalk(TEXT("palm.BoardWalk"), GPalmBoardWalk,
    TEXT("1: after F the character walks to the car door on his own legs before the boarding sequence. 0: the sequence starts at F (as before)."));

static float GPalmBoardWalkStop = .235f;
static FAutoConsoleVariableRef CVarPalmBoardWalkStop(TEXT("palm.BoardWalk.Stop"), GPalmBoardWalkStop, TEXT("Draft tuning: seconds of speed before the stand point at which the walk input ends."));
static float GPalmBoardWalkDoor = .36f;
static FAutoConsoleVariableRef CVarPalmBoardWalkDoor(TEXT("palm.BoardWalk.Door"), GPalmBoardWalkDoor, TEXT("Draft tuning: seconds the door opens before the boarding sequence starts."));
static int32 GPalmBoardWalkTrace = 0;
static FAutoConsoleVariableRef CVarPalmBoardWalkTrace(TEXT("palm.BoardWalk.Trace"), GPalmBoardWalkTrace, TEXT("Measurement only. 1: walk, panels and poses. 2: 32 clearance joints and soles. 3: include all posed bones for skinning checks."));

static float GPalmBoardWalkRunNear = 300.f;
static FAutoConsoleVariableRef CVarPalmBoardWalkRunNear(TEXT("palm.BoardWalk.RunNear"), GPalmBoardWalkRunNear, TEXT("F out of a run nearer than this many cm to the car's body starts the boarding sequence at once (no walk). 0: never."));

static float GPalmBoardWalkJogNear = 100.f;
static FAutoConsoleVariableRef CVarPalmBoardWalkJogNear(TEXT("palm.BoardWalk.JogNear"), GPalmBoardWalkJogNear, TEXT("F out of a jog with the stand point nearer than this many cm starts the boarding sequence at once (no walk). 0: never."));

static float GPalmBoardWalkFree = 38.f;
static FAutoConsoleVariableRef CVarPalmBoardWalkFree(TEXT("palm.BoardWalk.Free"), GPalmBoardWalkFree, TEXT("The walk to the door starts only when its way is free: swept with his capsule from this many cm above his feet. 0: no test."));

static int32 GPalmBoardWalkAim = 1;
static FAutoConsoleVariableRef CVarPalmBoardWalkAim(TEXT("palm.BoardWalk.Aim"), GPalmBoardWalkAim, TEXT("F with the aim button held. 1: the aim ends and he walks to the door. 0: no walk, the boarding sequence starts at once (as before)."));

static int32 GPalmExitAlways = 3;
static FAutoConsoleVariableRef CVarPalmExitAlways(TEXT("palm.ExitAlways"), GPalmExitAlways,
    TEXT("3: as 2, and F is never refused: with no place on the ground, on a flat piece or on his car he stands at the least bad place (the top of the rubble on or around the car, his capsule in nothing). 2: F in a standing car always gets him out; when the ground has no free place he stands on a lying piece of rubble or on his own car (roof, trunk, hood). 1: a walker at the door steps aside; with something solid at both doors he stands at the nearest free place beside or behind the car, and F is refused when there is none within 250 cm. 0: as before, F is refused while neither door has room. Start switch -PalmExitAlways=<0|1|2>."));

static FDelayedAutoRegisterHelper GPalmExitAlwaysStart(EDelayedRegisterRunPhase::EndOfEngineInit, []
{
    int32 Switch = 3;
    const bool bLine = FParse::Value(FCommandLine::Get(), TEXT("-PalmExitAlways="), Switch);
    if (bLine) CVarPalmExitAlways->Set(FMath::Clamp(Switch, 0, 3), ECVF_SetByCommandline);
    UE_LOG(LogTemp, Display, TEXT("PALM_EXITALWAYS value=%d from=%s"), FMath::Clamp(GPalmExitAlways, 0, 3), bLine ? TEXT("command-line") : TEXT("default"));
});

static int32 GPalmRideEnd = 1;
static FAutoConsoleVariableRef CVarPalmRideEnd(TEXT("palm.RideEnd"), GPalmRideEnd,
    TEXT("1: a hero who is dead in a vehicle's seat ends the ride at once (he is put out, the view is his, the game's own death on foot goes on). 0: as before, he stays in the seat until F. Start switch -PalmRideEnd=0."));
static FDelayedAutoRegisterHelper GPalmRideEndStart(EDelayedRegisterRunPhase::EndOfEngineInit, []
{
    int32 Switch = 1;
    const bool bLine = FParse::Value(FCommandLine::Get(), TEXT("-PalmRideEnd="), Switch);
    if (bLine) CVarPalmRideEnd->Set(Switch != 0 ? 1 : 0, ECVF_SetByCommandline);
    UE_LOG(LogTemp, Display, TEXT("PALM_RIDEEND value=%d from=%s"), GPalmRideEnd != 0 ? 1 : 0, bLine ? TEXT("command-line") : TEXT("default"));
});

static int32 GPalmBoardAbort = 1;
static float GPalmBoardDie = 0.f;
static FAutoConsoleVariableRef CVarPalmBoardDie(TEXT("palm.Board.Die"), GPalmBoardDie,
    TEXT("For a test: he is killed once, when this share of the next way into or out of a car is behind him; 2: at the wheel. 0: never."));
static FAutoConsoleVariableRef CVarPalmBoardAbort(TEXT("palm.BoardAbort"), GPalmBoardAbort,
    TEXT("1: a respawn, an arrest or a death ends a boarding or exit sequence in progress at once (he stays where the game put him, on foot). 0: as before, the sequence runs on and seats him. Start switch -PalmBoardAbort=0."));
static FDelayedAutoRegisterHelper GPalmBoardAbortStart(EDelayedRegisterRunPhase::EndOfEngineInit, []
{
    int32 Switch = 1;
    const bool bLine = FParse::Value(FCommandLine::Get(), TEXT("-PalmBoardAbort="), Switch);
    if (bLine) CVarPalmBoardAbort->Set(Switch != 0 ? 1 : 0, ECVF_SetByCommandline);
    UE_LOG(LogTemp, Display, TEXT("PALM_BOARDABORT value=%d from=%s"), GPalmBoardAbort != 0 ? 1 : 0, bLine ? TEXT("command-line") : TEXT("default"));
});

static int32 GPalmBoardOtherWay = 1;
static FAutoConsoleVariableRef CVarPalmBoardOtherWay(TEXT("palm.BoardOtherWay"), GPalmBoardOtherWay,
    TEXT("1: where something stands in the way to the door on his side, he goes round the other end of the car, or gets in by the other door. 0: nothing happens when he asks, as before."));

static int32 GPalmExitSlide = 2;
static FAutoConsoleVariableRef CVarPalmExitSlide(TEXT("palm.ExitSlide"), GPalmExitSlide,
    TEXT("Exit to a place that is not at the door, when the straight way goes through his own car. 0: the straight blend, as before. 1: round the car's corner. 2: no way shown, he stands at the place at once. 3: as 2, with the end of the getting-out played at the place. Start switch -PalmExitSlide=<0|1|2|3>."));
static FDelayedAutoRegisterHelper GPalmExitSlideStart(EDelayedRegisterRunPhase::EndOfEngineInit, []
{
    int32 Switch = 0;
    const bool bLine = FParse::Value(FCommandLine::Get(), TEXT("-PalmExitSlide="), Switch);
    if (bLine) CVarPalmExitSlide->Set(FMath::Clamp(Switch, 0, 3), ECVF_SetByCommandline);
    UE_LOG(LogTemp, Display, TEXT("PALM_EXITSLIDE value=%d from=%s"), FMath::Clamp(GPalmExitSlide, 0, 3), bLine ? TEXT("command-line") : TEXT("default"));
});

namespace
{
constexpr float WalkShortStep = 30.f;
constexpr float WalkNearDoor = 100.f;
constexpr float WalkLeafMargin = 30.f;
constexpr float WalkPreLength = 70.f;
constexpr float WalkLookAhead = 55.f;
constexpr float WalkBodyMargin = 10.f;
constexpr float WalkSeconds = 6.f;
constexpr float WalkStopSeconds = 2.f;
constexpr float WalkTunedTick = 1.f / 30.f;
constexpr float WalkJogFrom = 350.f, WalkJogUntil = 180.f;

bool CrossesBody(const FVector2D& A, const FVector2D& B, const FVector2D& Half)
{
    double T0 = 0., T1 = 1.;
    const FVector2D D = B - A;
    const double P[4] = {-D.X, D.X, -D.Y, D.Y};
    const double Q[4] = {A.X + Half.X, Half.X - A.X, A.Y + Half.Y, Half.Y - A.Y};
    for (int32 I = 0; I < 4; ++I)
    {
        if (FMath::Abs(P[I]) < 1.e-6) { if (Q[I] <= 0.) return false; continue; }
        const double T = Q[I] / P[I];
        if (P[I] < 0.) T0 = FMath::Max(T0, T); else T1 = FMath::Min(T1, T);
    }
    return T1 - T0 > 1.e-3;
}
using FSeat = FPalmSeatRow;
const FSeat* FindSeat(const FString& Model)
{
    static const FSeat Seats[] = {
#include "PalmVehicleSeats.inl"
    };
    if(const FSeat* PackSeat = PalmVehicleCabin::FindPackSeat(Model)) return PackSeat;
    for(const auto& Seat : Seats) if(Model == Seat.Model) return &Seat;
    return nullptr;
}
USkeletalMeshComponent* Appearance(ACharacter* Character)
{
    TInlineComponentArray<USkeletalMeshComponent*> Meshes(Character);
    for(auto* Mesh : Meshes)            // his own, or a passer-by's
        if((Mesh->GetFName() == TEXT("Outfit") || Mesh->GetFName() == TEXT("ResidentOutfit")) && Mesh->GetSkeletalMeshAsset()) return Mesh;
    return Character->GetMesh();
}
float Ramp(float X, float From, float To)
{
    return FMath::SmoothStep(0.f, 1.f, FMath::Clamp((X-From)/(To-From), 0.f, 1.f));
}
bool LowCockpit(const FString& Id)
{
    return Id == TEXT("Scythe") || Id == TEXT("Meteora") || Id == TEXT("Vespera") || Id == TEXT("Calima")
        || Id == TEXT("Cybertruck") || Id == TEXT("SU7") || Id == TEXT("ModelS");
}
// The left panel of the coupe in its own space, cut out of the mesh: from and to, in millimetres. The right one is its mirror image.
constexpr int16 LiftPanel[][6] =
{
    {83,-11,-345,94,7,-295}, {58,-53,-295,94,8,-206}, {35,-80,-205,94,8,-115}, {3,-108,-115,94,7,65}, {28,-85,65,184,-2,155},
    {75,-43,155,93,-25,191}, {113,-143,-565,184,-5,-475}, {100,-141,-475,184,3,-385}, {93,-189,-385,184,7,-296}, {93,-244,-295,364,14,65},
    {93,-111,155,183,-26,245}, {141,-127,245,183,-85,266}, {183,-244,-564,274,10,-295}, {185,-233,65,454,8,155}, {183,-228,155,1695,-13,245},
    {183,-212,245,274,-90,305}, {273,-248,-562,364,10,-385}, {273,-251,-385,454,16,-295}, {273,-211,245,454,-86,335}, {352,-193,335,361,-186,341},
    {364,-244,-555,634,-11,-475}, {364,-254,-475,724,11,-384}, {363,-260,-294,454,17,-25}, {363,-222,-25,544,10,65}, {364,-216,335,454,-108,395},
    {453,-278,-385,544,19,-25}, {454,-274,65,724,10,155}, {453,-207,245,544,-48,335}, {453,-236,335,544,-41,425}, {496,-148,425,544,-79,447},
    {543,-263,-385,1084,19,-295}, {543,-283,-295,724,21,66}, {543,-205,245,634,12,335}, {543,-238,335,634,21,425}, {543,-254,425,634,-14,458},
    {633,-241,-542,904,-22,-475}, {633,-202,245,814,58,335}, {633,-229,335,814,76,425}, {633,-272,425,724,35,489}, {723,-254,-475,1174,-6,-384},
    {724,-281,-295,1084,21,-25}, {723,-218,-25,1173,7,65}, {723,-232,65,1354,8,155}, {723,-287,425,814,35,515}, {810,-286,515,812,-284,516},
    {813,-200,245,1354,-52,336}, {813,-217,335,1084,-146,425}, {813,-284,425,1264,-205,515}, {826,-301,515,903,-281,538}, {903,-239,-530,1174,-24,-474},
    {904,-315,515,994,-276,561}, {994,-331,515,1174,-272,584}, {1083,-256,-385,1354,2,-295}, {1083,-270,-295,1174,17,-25}, {1083,-209,335,1444,-122,425},
    {1173,-199,-518,1444,-27,-475}, {1174,-257,-475,1618,-24,-384}, {1173,-251,-295,1354,17,-25}, {1173,-236,-25,1714,3,65}, {1173,-335,515,1593,-260,591},
    {1263,-266,425,1618,-196,515}, {1354,-262,-385,1623,-4,-295}, {1353,-261,-295,1714,18,-115}, {1354,-247,-115,1714,9,-25}, {1353,-227,65,1714,-10,155},
    {1353,-221,245,1623,-47,335}, {1443,-191,-506,1533,-33,-475}, {1444,-208,335,1624,-116,425}, {1534,-48,-489,1547,-39,-475}, {1624,-186,-382,1688,-10,-295},
    {1623,-172,245,1673,-44,335}, {1623,-197,335,1649,-111,405}, {1713,-178,-262,1760,14,-205}, {1713,-179,-203,1784,18,-115}, {1714,-175,-115,1769,-1,-33},
    {1713,-110,-23,1745,-5,60}, {1714,-19,66,1720,-13,79}
};

// Which boxes of the panel lie together: where nothing touches the lot of them, they are not looked at one by one.
constexpr int32 LiftLots = 12;
constexpr uint8 LiftLot[] = {
    0, 0, 0, 0, 0, 3, 1, 1, 0, 1, 3, 3, 1, 3, 6, 3, 1, 1, 4, 3, 2, 2, 2, 2, 4, 2, 5, 4, 4, 4,
    6, 2, 4, 5, 5, 2, 5, 5, 5, 6, 6, 6, 7, 5, 6, 8, 8, 8, 6, 7, 8, 8, 7, 7, 8, 7, 9, 7, 10, 8,
    11, 9, 10, 10, 11, 11, 9, 11, 9, 9, 11, 11, 9, 10, 10, 10, 11
};
// While he looks for his way out the panel is asked after several times, and nothing moves in between.
struct FLiftKnown { bool bOn = false, bHas[2] = {false, false}; float Open[2] = {0.f, 0.f}; FString Met[2]; } GLiftKnown;

// How far the panel of the coupe can rise before it meets something that does
// not step aside, 0 to 1: its own swing (PalmCalimaLift::Swing) in small steps.
float LiftRisesNow(const APalmVehicle& Car, const ACharacter* Person, const FTransform& Model, float Side, FString* Met)
{
    FCollisionQueryParams Q(SCENE_QUERY_STAT(PalmLiftRises),false,&Car);
    Q.AddIgnoredActor(Person);
    Q.IgnoreMask=UPalmHotelLobby::Lets(Car);
    for (TActorIterator<APalmPed> It(Car.GetWorld()); It; ++It) Q.AddIgnoredActor(*It);
    const FVector Pin(80.92,Side*102.88,73.32), Middle(89.4,Side*13.,1.3), Extent(89.1,20.8,57.9);
    constexpr int32 Steps=40, Stride=5;
    static const TArray<FBox> Lots=[]
    {
        TArray<FBox> Out;
        Out.Init(FBox(ForceInit),LiftLots);
        for (int32 I=0; I<int32(UE_ARRAY_COUNT(LiftPanel)); ++I)
        {
            const int16 (&B)[6]=LiftPanel[I];
            Out[LiftLot[I]]+=FVector(B[0],B[1],B[2])*.1;
            Out[LiftLot[I]]+=FVector(B[3],B[4],B[5])*.1;
        }
        return Out;
    }();
    const auto LiesAt=[&](int32 I)
    {
        const float Opening=float(I)/Steps;
        const auto Ease=[Opening](float From,float To) { return double(FMath::SmoothStep(From,To,Opening)); };
        const double Yaw=-Side*4.1*Ease(0.f,.043f)*(1.-Ease(.103f,.259f));
        const FVector Travel(0.,Side*(2.6*Ease(0.f,.102f)+19.*Ease(.083f,.335f)),.8*Ease(0.f,.076f));
        const FQuat Turn=FQuat(FVector::YAxisVector,FMath::DegreesToRadians(77.*Ease(.286f,1.f)))*FQuat(FVector::ZAxisVector,FMath::DegreesToRadians(Yaw+180.));
        return FTransform(Turn,Pin+Travel);
    };
    FBox Swept(ForceInit);
    bool bNear=true;
    for (int32 I=1; I<=Steps; ++I)
    {
        if ((I-1)%Stride==0)
        {
            // First the whole of it over the next few steps.
            Swept=FBox(ForceInit);
            for (int32 K=I; K<I+Stride && K<=Steps; ++K)
                for (int32 Corner=0; Corner<8; ++Corner)
                    Swept+=LiesAt(K).TransformPosition(Middle+Extent*FVector(Corner&1 ? 1. : -1.,Corner&2 ? 1. : -1.,Corner&4 ? 1. : -1.));
            bNear=Car.GetWorld()->OverlapBlockingTestByChannel(Model.TransformPosition(Swept.GetCenter()),Model.GetRotation(),ECC_Pawn,FCollisionShape::MakeBox(Swept.GetExtent()+FVector(.2)),Q);
        }
        if (!bNear) continue;
        const FTransform At=LiesAt(I);
        const FQuat Turn=At.GetRotation(), Lies=Model.GetRotation()*Turn;
        const auto Meets=[&](const FVector& Center, const FVector& Size)
        {
            TArray<FOverlapResult> Found;
            Car.GetWorld()->OverlapMultiByChannel(Found,Model.TransformPosition(At.GetLocation()+Turn.RotateVector(Center)),Lies,ECC_Pawn,FCollisionShape::MakeBox(Size),Q);
            for (const FOverlapResult& One : Found)
            {
                if (!One.bBlockingHit) continue;
                if (Met) *Met=GetNameSafe(One.GetActor());
                return true;
            }
            return false;
        };
        if (!Meets(Middle,Extent)) continue;
        int8 Has[LiftLots];
        for (int8& One : Has) One=-1;
        for (int32 Part=0; Part<int32(UE_ARRAY_COUNT(LiftPanel)); ++Part)
        {
            const int16 (&B)[6]=LiftPanel[Part];
            int8& Lot=Has[LiftLot[Part]];
            if (Lot<0)
            {
                const FVector Mid=Lots[LiftLot[Part]].GetCenter();
                Lot=Car.GetWorld()->OverlapBlockingTestByChannel(Model.TransformPosition(At.GetLocation()+Turn.RotateVector(FVector(Mid.X,-Side*Mid.Y,Mid.Z))),Lies,ECC_Pawn,
                    FCollisionShape::MakeBox(Lots[LiftLot[Part]].GetExtent()+FVector(.4)),Q);
            }
            if (Lot==0) continue;
            if (Meets(FVector(B[0]+B[3],-Side*(B[1]+B[4]),B[2]+B[5])*.05,FVector(FMath::Max(.3,(B[3]-B[0])*.05),FMath::Max(.3,(B[4]-B[1])*.05),FMath::Max(.3,(B[5]-B[2])*.05)))) return float(I-1)/Steps;
        }
    }
    return 1.f;
}
float LiftRises(const APalmVehicle& Car, const ACharacter* Person, const FTransform& Model, float Side, FString* Met = nullptr)
{
    if (!GLiftKnown.bOn) return LiftRisesNow(Car,Person,Model,Side,Met);
    const int32 I=Side<0.f ? 0 : 1;
    if (!GLiftKnown.bHas[I])
    {
        GLiftKnown.Met[I]=FString();
        GLiftKnown.Open[I]=LiftRisesNow(Car,Person,Model,Side,&GLiftKnown.Met[I]);
        GLiftKnown.bHas[I]=true;
    }
    if (Met && !GLiftKnown.Met[I].IsEmpty()) *Met=GLiftKnown.Met[I];
    return GLiftKnown.Open[I];
}
// Reserve the raised panel's volume when choosing doors. A low awning
// over the left sill may still leave a usable way in through the right.
// The lower box starts at the height of an ordinary kerb: the panel clears that, but not one 2 cm higher.
bool LiftRoom(const APalmVehicle& Car, const ACharacter* Person, const FTransform& Model, float Side)
{
    FCollisionQueryParams Q(SCENE_QUERY_STAT(PalmLiftRoom),false,&Car);
    Q.AddIgnoredActor(Person);
    Q.IgnoreMask=UPalmHotelLobby::Lets(Car);
    const auto Open = [&](const FVector& Spot,const FVector& Extent)
    {
        return !Car.GetWorld()->OverlapBlockingTestByChannel(Model.TransformPosition(Spot),Model.GetRotation(),
            ECC_Pawn,FCollisionShape::MakeBox(Extent),Q);
    };
    if (Open({22.,Side*102.,202.},{125.,34.,70.}) && Open({-7.,Side*122.,76.5},{95.,14.,59.5})) return true;
    // Something is in those boxes. It may still be out of the way of the panel
    // itself; nobody on foot may be. Short of the top there is no way out under
    // the edge: at 85 % his head, at 90 % his shin would touch it.
    for (TActorIterator<APalmPed> It(Car.GetWorld()); It; ++It)
    {
        const FVector At=Model.InverseTransformPosition(It->GetActorLocation());
        if (It->GetActorEnableCollision() && FMath::Abs(At.X-10.)<165. && Side*At.Y>40. && Side*At.Y<176. && FMath::Abs(At.Z-100.)<230.) return false;
    }
    return LiftRises(Car,Person,Model,Side)>=1.f;
}

float DoorAngleFraction(float IntoSeat, float ApproachFraction)
{
    const float SeatPhase = FMath::Clamp((IntoSeat - ApproachFraction) / (1.f - ApproachFraction), 0.f, 1.f);
    return Ramp(IntoSeat, ApproachFraction * .76f, ApproachFraction + (1.f - ApproachFraction) * .30f)
        * (1.f - Ramp(SeatPhase, .69f, 1.f));
}
FTransform Mix(const FTransform& A, const FTransform& B, float Alpha)
{
    FTransform Out;
    Out.Blend(A, B, Alpha);
    return Out;
}
// Four lines of eight transforms each stay below the log line limit.
// Use the final rendered pose for clearance, not the locomotion capsule.
void TraceRiderPose(UPoseableMeshComponent& Rider, const FTransform& Root, const TCHAR* Label)
{
    FString Marks;
    int32 Count = 0;
    for (const TCHAR* Joint : {
        TEXT("root"),TEXT("pelvis"),TEXT("spine_01"),TEXT("spine_02"),
        TEXT("spine_03"),TEXT("spine_04"),TEXT("spine_05"),TEXT("neck_01"),
        TEXT("neck_02"),TEXT("head"),TEXT("thigh_l"),TEXT("calf_l"),
        TEXT("foot_l"),TEXT("ball_l"),TEXT("clavicle_l"),TEXT("upperarm_l"),
        TEXT("lowerarm_l"),TEXT("hand_l"),TEXT("thigh_r"),TEXT("calf_r"),
        TEXT("foot_r"),TEXT("ball_r"),TEXT("clavicle_r"),TEXT("upperarm_r"),
        TEXT("lowerarm_r"),TEXT("hand_r"),TEXT("middle_01_l"),TEXT("index_01_l"),
        TEXT("pinky_01_l"),TEXT("middle_01_r"),TEXT("index_01_r"),TEXT("pinky_01_r")})
    {
        const FTransform Bone = Rider.GetBoneTransformByName(Joint,EBoneSpaces::ComponentSpace) * Root;
        const FVector P = Bone.GetLocation();
        const FQuat Q = Bone.GetRotation();
        Marks += FString::Printf(TEXT(" %s=%.6f,%.6f,%.6f,%.6f,%.4f,%.4f,%.4f"),Joint,Q.X,Q.Y,Q.Z,Q.W,P.X,P.Y,P.Z);
        if (++Count % 8 == 0)
        {
            UE_LOG(LogTemp,Display,TEXT("%s %d%s"),Label,Count,*Marks);
            Marks.Reset();
        }
    }
}
// Optional offline skinning trace. The sparse pose is sufficient for the
// legs, but extending it by rest offsets would straighten the fingers at
// the door, count them through the rim and lose twists in the forearm.
void TraceRiderSkin(UPoseableMeshComponent& Rider, const FTransform& Root)
{
    const auto& Ref=Rider.GetSkinnedAsset()->GetRefSkeleton();
    const int32 Count=Rider.BoneSpaceTransforms.Num();
    if (Count!=Ref.GetNum()) return;
    TArray<FTransform> Posed;
    Posed.SetNumUninitialized(Count);
    FString Row;
    for (int32 Index=0; Index<Count; ++Index)
    {
        const int32 Parent=Ref.GetParentIndex(Index);
        Posed[Index]=Parent==INDEX_NONE ? Rider.BoneSpaceTransforms[Index] :
            Rider.BoneSpaceTransforms[Index]*Posed[Parent];
        const FTransform Bone=Posed[Index]*Root;
        const FVector P=Bone.GetTranslation(), S=Bone.GetScale3D();
        const FQuat Q=Bone.GetRotation();
        Row+=FString::Printf(TEXT(" %s=%.6f,%.6f,%.6f,%.6f,%.4f,%.4f,%.4f,%.5f,%.5f,%.5f"),
            *Ref.GetBoneName(Index).ToString(),Q.X,Q.Y,Q.Z,Q.W,P.X,P.Y,P.Z,S.X,S.Y,S.Z);
        if ((Index+1)%6==0 || Index+1==Count)
        {
            UE_LOG(LogTemp,Display,TEXT("PALM_SKIN_ALL %d/%d%s"),Index+1,Count,*Row);
            Row.Reset();
        }
    }
}
void PlaceLimb(UPoseableMeshComponent* Rider, FName Upper, FName Lower, FName Tip,
    const FVector& Target, const FVector& Pole, float Weight = 1.f)
{
    constexpr auto Space = EBoneSpaces::ComponentSpace;
    const FTransform Local = Rider->GetRelativeTransform();
    auto Bone = [Rider](FName Name) { return Rider->GetBoneTransformByName(Name, EBoneSpaces::ComponentSpace); };
    if(Rider->GetBoneIndex(Upper)==INDEX_NONE || Rider->GetBoneIndex(Lower)==INDEX_NONE || Rider->GetBoneIndex(Tip)==INDEX_NONE) return;
    const int32 UpperIndex = Rider->GetBoneIndex(Upper), LowerIndex = Rider->GetBoneIndex(Lower);
    const FTransform UpperBefore = Rider->BoneSpaceTransforms[UpperIndex], LowerBefore = Rider->BoneSpaceTransforms[LowerIndex];
    FTransform A=Bone(Upper), B=Bone(Lower);
    const FVector Origin=A.GetLocation(), Mid=B.GetLocation(), End=Bone(Tip).GetLocation();
    const double First=FVector::Distance(Origin,Mid), Second=FVector::Distance(Mid,End);
    if(First<1. || Second<1.) return;
    const FVector Goal=Local.InverseTransformPosition(Target);
    const FVector Dir=(Goal-Origin).GetSafeNormal();
    const double Length=FMath::Clamp(FVector::Distance(Goal,Origin),FMath::Abs(First-Second)+.01,First+Second-.01);
    const double Along=(First*First+Length*Length-Second*Second)/(2.*Length);
    const FVector Side=FVector::VectorPlaneProject(Local.InverseTransformVectorNoScale(Pole),Dir).GetSafeNormal();
    const FVector Bend=Origin+Dir*Along+Side*FMath::Sqrt(FMath::Max(0.,First*First-Along*Along));
    A.SetRotation(FQuat::FindBetweenNormals((Mid-Origin).GetSafeNormal(),(Bend-Origin).GetSafeNormal())*A.GetRotation());
    Rider->SetBoneTransformByName(Upper,A,Space);
    B=Bone(Lower);
    const FVector Start=B.GetLocation();
    const FVector Desired=(Origin+Dir*Length-Start).GetSafeNormal();
    B.SetRotation(FQuat::FindBetweenNormals((Bone(Tip).GetLocation()-Start).GetSafeNormal(),Desired)*B.GetRotation());
    Rider->SetBoneTransformByName(Lower,B,Space);
    if (Weight < 1.f)
    {
        Rider->BoneSpaceTransforms[UpperIndex] = Mix(UpperBefore, Rider->BoneSpaceTransforms[UpperIndex], Weight);
        Rider->BoneSpaceTransforms[LowerIndex] = Mix(LowerBefore, Rider->BoneSpaceTransforms[LowerIndex], Weight);
        Rider->MarkRefreshTransformDirty();
    }
}
// The plain blend between standing and sitting takes the feet through the road on the way: each shoe is held just above whatever is under it, the knee giving way.
// A kerb is felt a step ahead, so the shoe goes up and down it gradually.
void KeepSolesUp(UPoseableMeshComponent* Rider, double Floor, float Weight, const FCollisionQueryParams& Query)
{
    const USkinnedAsset* const Mesh = Rider ? Rider->GetSkinnedAsset() : nullptr;
    UWorld* const World = Rider ? Rider->GetWorld() : nullptr;
    if (!Mesh || !World || Weight <= 0.f) return;
    constexpr double Ball = 12., Shoe = 15., Ahead = 62.;
    const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
    const auto Rest = [&Ref](int32 Bone)
    {
        FTransform Out = FTransform::Identity;
        for (; Bone != INDEX_NONE; Bone = Ref.GetParentIndex(Bone)) Out = Out * Ref.GetRefBonePose()[Bone];
        return Out;
    };
    const auto Ground = [&](double X, double Y, double& Z, FVector& Up)
    {
        FHitResult Hit;
        if (!World->SweepSingleByObjectType(Hit, FVector(X, Y, Floor + 60.), FVector(X, Y, Floor - 60.), FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(Ball), Query)
            || Hit.bStartPenetrating || Hit.ImpactNormal.Z < .65f) return false;
        Up = Hit.ImpactNormal;
        Z = Hit.Location.Z - Ball / Up.Z;
        return FMath::Abs(Z - Floor) < 45.;
    };
    const FName Names[2][4] = {{TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"), TEXT("ball_l")}, {TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r"), TEXT("ball_r")}};
    for (const auto& N : Names)
    {
        const int32 Foot = Ref.FindBoneIndex(N[2]), Toe = Ref.FindBoneIndex(N[3]);
        if (Foot == INDEX_NONE || Toe == INDEX_NONE) continue;
        const FTransform Bones[2] = {Rest(Foot), Rest(Toe)}, Body = Rider->GetComponentTransform();
        const FVector Front = (Bones[1].GetLocation() - Bones[0].GetLocation()).GetSafeNormal2D(), Out(-Front.Y, Front.X, 0.);
        FVector Sole[8], Mid = FVector::ZeroVector;
        double Low = 1.e9;
        for (int32 I = 0; I < 8; ++I)
        {
            const FTransform& Bone = Bones[I / 4];
            const FVector At = FVector(Bone.GetLocation().X, Bone.GetLocation().Y, 0.) + Front * (I < 4 ? (I & 2 ? 6. : -7.) : (I & 2 ? 7. : 0.)) + Out * (I & 1 ? 4. : -4.);
            Sole[I] = (Rider->GetBoneTransformByName(N[2 + I / 4], EBoneSpaces::ComponentSpace) * Body).TransformPosition(Bone.InverseTransformPosition(At));
            Low = FMath::Min(Low, Sole[I].Z);
            if (I == 0 || I == 1 || I == 6 || I == 7) Mid += Sole[I] * .25;
        }
        double Z = 0., Rise = 0.;
        FVector Up = FVector::UpVector;
        if (Low > Floor + 48. || !Ground(Mid.X, Mid.Y, Z, Up)) continue;
        const auto Slope = [&](double X, double Y) { return Z - (Up.X * (X - Mid.X) + Up.Y * (Y - Mid.Y)) / Up.Z; };
        for (int32 I = 0; I < 24; ++I)
        {
            const double Far = Shoe * (1 + I / 8), Turn = UE_DOUBLE_PI * (I + .5 * (I / 8)) / 4., X = Mid.X + FMath::Cos(Turn) * Far, Y = Mid.Y + FMath::Sin(Turn) * Far;
            double There = 0.;
            FVector Tilt = Up;
            if (Ground(X, Y, There, Tilt)) Rise = FMath::Max(Rise, (There - Slope(X, Y)) * (Ahead - Far) / (Ahead - Shoe));
        }
        double Need = 0.;
        for (const FVector& At : Sole) Need = FMath::Max(Need, Slope(At.X, At.Y) + Rise - At.Z - .4);
        if (Need <= 0.) continue;
        const double Lift = (Need + 3. * Ramp(float(Need), 4.f, 14.f)) * Weight;
        const FTransform Local = Rider->GetRelativeTransform(), Was = Rider->GetBoneTransformByName(N[2], EBoneSpaces::ComponentSpace);
        const auto At = [&](int32 Bone) { return Local.TransformPosition(Rider->GetBoneLocationByName(N[Bone], EBoneSpaces::ComponentSpace)); };
        const FVector Goal = Local.TransformPosition(Body.InverseTransformPosition(Body.TransformPosition(Was.GetLocation()) + FVector(0., 0., Lift)));
        PlaceLimb(Rider, N[0], N[1], N[2], Goal, At(1) - (At(0) + At(2)) * .5 + Local.TransformVectorNoScale(FVector::YAxisVector) * FMath::Min(Lift, 10.));
        FTransform Set = Rider->GetBoneTransformByName(N[2], EBoneSpaces::ComponentSpace);
        Set.SetRotation(Was.GetRotation());
        Rider->SetBoneTransformByName(N[2], Set, EBoneSpaces::ComponentSpace);
    }
    Rider->RefreshBoneTransforms();
}
#include "PalmCalimaTransfer.inl"
#include "PalmSolanoTransfer.inl"
#include "PalmEVTransfer.inl"

/** Which way a knee bends. With the feet ahead of him and higher than the hips it goes up, or his shins would lie down sideways in the console. */
FVector KneeWay(const FVector& Foot, double HipZ, double Aside)
{
    return Foot.Z > HipZ ? FVector(0, Aside < 0. ? -.6 : .6, 1) : FVector(1, Aside, .14);
}
/** The looks of somebody as a body of its own in a car, with the hip on that place and the trunk as far back as the seat leans. */
UPoseableMeshComponent* SitDown(AActor& Car, USceneComponent& Root, USkeletalMeshComponent& Source, const FVector& Pelvis, float Lean, const TCHAR* Name)
{
    auto* Body=NewObject<UPoseableMeshComponent>(&Car, MakeUniqueObjectName(&Car, UPoseableMeshComponent::StaticClass(), Name));
    Car.AddInstanceComponent(Body);
    Body->SetupAttachment(&Root);
    Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Body->bReceivesDecals = false;          // sand and dirt lie on the ground and not on his shoes, as on the one whose looks these are
    Body->RegisterComponent();
    Body->SetSkinnedAssetAndUpdate(Source.GetSkeletalMeshAsset());
    for(int32 Slot=0;Slot<Source.GetNumMaterials();++Slot) Body->SetMaterial(Slot,Source.GetMaterial(Slot));
    constexpr auto Space=EBoneSpaces::ComponentSpace;
    const FQuat MeshRotation=FRotator(0,-90,0).Quaternion();
    auto Bone=[Body](FName Part){return Body->GetBoneTransformByName(Part,EBoneSpaces::ComponentSpace);};
    const FVector Hip=Bone(TEXT("pelvis")).GetLocation();
    Body->SetRelativeLocationAndRotation(Pelvis+FVector(0,0,9)-MeshRotation.RotateVector(Hip),MeshRotation);
    if(Lean!=0.f && Body->GetBoneIndex(TEXT("spine_01"))!=INDEX_NONE && Body->GetBoneIndex(TEXT("head"))!=INDEX_NONE)
    {
        const FQuat Back(FVector::XAxisVector,FMath::DegreesToRadians(Lean));
        FTransform Spine=Bone(TEXT("spine_01"));
        Spine.SetRotation(Back*Spine.GetRotation());
        Body->SetBoneTransformByName(TEXT("spine_01"),Spine,Space);
        FTransform Head=Bone(TEXT("head"));
        Head.SetRotation(Back.Inverse()*Head.GetRotation());
        Body->SetBoneTransformByName(TEXT("head"),Head,Space);
    }
    return Body;
}
struct FLegBones
{
    FName Hip, Knee, Ankle, Toe;
};
const FLegBones LegBones[2] = {
    {TEXT("thigh_l"),TEXT("calf_l"),TEXT("foot_l"),TEXT("ball_l")},
    {TEXT("thigh_r"),TEXT("calf_r"),TEXT("foot_r"),TEXT("ball_r")}
};

double LegSpan(double Femur, double Shin, double FlexDegrees)
{
    return FMath::Sqrt(Femur*Femur + Shin*Shin + 2.*Femur*Shin*FMath::Cos(FMath::DegreesToRadians(FlexDegrees)));
}
FQuat SegmentFrame(const FVector& Along, const FVector& Hinge)
{
    return FRotationMatrix::MakeFromXZ(Along,Hinge).ToQuat();
}

bool ExitAlwaysOn() { return GPalmExitAlways != 0; }

struct FExitAlwaysState
{
    TWeakObjectPtr<const AActor> Car;
    int32 Why = 0;
    FVector DoorPoint = FVector::ZeroVector;
    float CutInto = -1.f;
    float FreeInto = 1.f;
    FTransform CutRoot, FreeRoot;
    bool bHaveFree = false;
    bool bHangs = false;
    bool bFarPlace = false;
    float BlendTime = 0.f, BlendSeconds = 0.f;
    int32 Asked = 0;
    float Began = 0.f;
    TMap<TWeakObjectPtr<const AActor>, FVector> Steps;

    int32 Where = 0;
    TWeakObjectPtr<const UPrimitiveComponent> Floor;
    float FloorZ = 0.f;
    bool bFloorMoved = false;

    int32 Slide = 0;
    TArray<FVector> Way;
    float WayLength = 0.f;
    float StepInto = 0.f;
    float SoleRest = 0.f;
    float DoorAtCut = 0.f;
    float DoorMax = 1.f;
};
FExitAlwaysState GExit;

struct FBoardHold
{
    TWeakObjectPtr<const AActor> Car;
    FVector At = FVector::ZeroVector;
    bool bEnter = false, bAttached = false;
};
FBoardHold GBoardHold;

const TCHAR* ExitWhereName(int32 Where)
{
    return Where == 1 ? TEXT("rubble") : Where == 2 ? TEXT("roof") : Where == 3 ? TEXT("hood") : Where == 4 ? TEXT("trunk") : TEXT("ground");
}

constexpr float ExitReach = 250.f;
constexpr float ExitStepHeight = 38.f;
constexpr float ExitRubbleUp = 150.f;
constexpr float ExitRubbleFlat = .80f;
constexpr float ExitRubbleNear = 115.f;

struct FExitProbe
{
    UWorld* World = nullptr;
    const AActor* Car = nullptr;
    const AActor* Hero = nullptr;
    FTransform Model;
    FVector2D Body = FVector2D::ZeroVector;
    FVector2D Hull = FVector2D::ZeroVector;
    float Radius = 34.f, Half = 88.f;
    float TopZ = 0.f;
    float RoofZ = 0.f;
    float RoofX = 0.f;
    FTransform Own;                                 // his own car and its box
    FVector Box = FVector::ZeroVector;
};

// The box his own car drives with. A slanting crash draws the body up to half a metre to one side of it, and with the body the place at the door;
// no query tells, as they all leave his own car out.
constexpr double ExitOffBox = 2.;
bool InOwnBox(const FTransform& Car, const FVector& Box, float Radius, const FVector& Point)
{
    const FVector In = Car.InverseTransformPosition(Point);
    return FMath::Abs(In.Y) < Box.Y + Radius + ExitOffBox - .01 && FMath::Abs(In.X) < Box.X + Radius + ExitOffBox - .01;
}
FVector OffOwnBox(const FTransform& Car, const FVector& Box, float Radius, const FVector& Point)
{
    if (!InOwnBox(Car, Box, Radius, Point)) return Point;
    FVector In = Car.InverseTransformPosition(Point);
    In.Y = (In.Y < 0. ? -1. : 1.) * (Box.Y + Radius + ExitOffBox);
    return Car.TransformPosition(In);
}

FCollisionQueryParams ExitSolidQuery(const FExitProbe& P)
{
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmExitSolid), false, P.Car);
    Query.AddIgnoredActor(P.Hero);
    for (TActorIterator<APalmPed> It(P.World); It; ++It) Query.AddIgnoredActor(*It);
    return Query;
}

// Set while he asks for the place at the door whatever he would stand on there: there is no other.
static bool GExitAnyStand = false;

// The movement looks for his floor with a box as wide as his capsule. Whatever reaches into that and is no higher than a step is what he would stand on,
// wherever his shoes are. A pavement may carry him so, with one shoe up there. The top of a post may not: he would be up on it from one picture to the next.
template <typename TLook>
bool StandsOnPost(const FExitProbe& P, uint8 Mask, const FVector& Ground, bool bUnderOnly, TLook&& Look)
{
    // How much of the ground around it is as high as this place.
    const auto Level = [&](const FVector& At, double Ring)
    {
        int32 Same = 0;
        for (int32 I = 0; I < 8; ++I)
        {
            const double X = Ring * FMath::Cos(I * UE_DOUBLE_PI / 4.), Y = Ring * FMath::Sin(I * UE_DOUBLE_PI / 4.);
            FHitResult Near;
            if (!Look(FVector(At.X + X, At.Y + Y, Ground.Z), Near) || Near.ImpactNormal.Z < .65f) continue;
            Same += FMath::Abs(Near.ImpactPoint.Z - At.Z + (Near.ImpactNormal.X * X + Near.ImpactNormal.Y * Y) / Near.ImpactNormal.Z) < 5.;
        }
        return Same;
    };
    // Making do: room for a shoe at least, and a post beside him that lifts his capsule no more than a kerb does.
    if (bUnderOnly ? Level(Ground, 20.) < 3 : Level(Ground, 30.) < 2) return true;
    FCollisionQueryParams Solid = ExitSolidQuery(P);
    Solid.IgnoreMask = Mask;
    const double Wide = P.Radius * .707;
    // As the movement does it: turned by an eighth.
    FHitResult Hit;
    return P.World->SweepSingleByChannel(Hit, Ground + FVector(0., 0., 52.), Ground + FVector(0., 0., 5.), FQuat(FVector::UpVector, UE_DOUBLE_PI * .25), ECC_Pawn, FCollisionShape::MakeBox(FVector(Wide, Wide, 1.)), Solid)
        && !Hit.bStartPenetrating && Hit.GetComponent() && Hit.GetComponent()->GetCollisionObjectType() == ECC_WorldStatic
        && Hit.ImpactPoint.Z > Ground.Z + (bUnderOnly ? 17.5 : 0.) && (Level(Hit.ImpactPoint, 30.) < 2 || Level(Hit.ImpactPoint, 20.) < 3);
}

// Goes: whether he gets there and may stand there. One place that will not do is no reason to give up the next.
template <typename TFloor, typename TGoes>
bool FindExitPlace(const FExitProbe& P, TFloor&& Floor, float Side, const FVector2D& Door, FVector& OutPlace, float& OutMoved, int32& OutGroup, float Within, TGoes&& Goes)
{
    struct FCandidate { FVector2D At; double Way; int32 Group; bool bFine = false; };
    TArray<FCandidate> Candidates;
    const float R = P.Radius;
    for (const float Off : {R + 2.f, R + 10.f, R + 18.f, R + 45.f, R + 80.f, R + 120.f, R + 165.f, ExitReach})
    {
        const double X = P.Body.X + Off, Y = P.Body.Y + Off;
        for (double A = -P.Body.X; A <= P.Body.X + .5; A += 30.)
        {
            Candidates.Add({FVector2D(A, Side * Y), 0., 0});
            Candidates.Add({FVector2D(A, -Side * Y), 0., 2});
        }
        for (double B = -Y; B <= Y + .5; B += 30.)
        {
            Candidates.Add({FVector2D(-X, B), 0., 0});
            Candidates.Add({FVector2D(X, B), 0., 1});
        }
    }
    // At the door itself those rows are too far apart: a post is no wider than a hand.
    if (Within >= 0.f && Within <= 25.f)
        for (const double Off : {7., 14., 21.})
            for (int32 I = 0; I < 8; ++I)
                Candidates.Add({FVector2D(Door.X + Off * FMath::Cos(I * UE_DOUBLE_PI / 4.), Door.Y + Side * Off * FMath::Sin(I * UE_DOUBLE_PI / 4.)), 0., 0, true});
    for (FCandidate& C : Candidates) C.Way = FVector2D::Distance(C.At, Door);
    Candidates.Sort([](const FCandidate& A, const FCandidate& B) { return A.Group != B.Group ? A.Group < B.Group : A.Way < B.Way; });

    FHitResult Under;
    const bool bUnder = Floor(P.Model.GetLocation(), Under);
    FCollisionQueryParams Clear(SCENE_QUERY_STAT(PalmExitPlace), false, P.Car);
    Clear.AddIgnoredActor(P.Hero);
    const FCollisionQueryParams Solid = ExitSolidQuery(P);
    const FVector2D Inside(FMath::Max(0., P.Hull.X - R), FMath::Max(0., P.Hull.Y - R));
    const float TestHalf = FMath::Max(R * .85f, P.Half - ExitStepHeight * .5f);
    for (const FCandidate& C : Candidates)
    {
        // They lie in order: all that follow are on another side of the car or further off than he goes on his own feet.
        if (Within >= 0.f && (C.Group != 0 || float(C.Way) > Within)) break;
        FVector Place = P.Model.TransformPosition(FVector(C.At.X, C.At.Y, 0));
        if (InOwnBox(P.Own, P.Box, R, Place)) continue;
        FHitResult Ground;
        if (!Floor(Place, Ground) || Ground.ImpactNormal.Z < .65f || FMath::Abs(Ground.ImpactPoint.Z - Place.Z) > 75.f) continue;
        if (bUnder && FMath::Abs(Ground.ImpactPoint.Z - Under.ImpactPoint.Z) > 50.f) continue;
        Place.Z = Ground.ImpactPoint.Z + P.Half + 4.f;
        if (P.World->OverlapBlockingTestByChannel(Place, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(R, P.Half), Clear)) continue;

        FVector From = P.Model.TransformPosition(FVector(FMath::Clamp(C.At.X, -Inside.X, Inside.X), FMath::Clamp(C.At.Y, -Inside.Y, Inside.Y), 0));
        FVector To = Place;
        From.Z = To.Z = Ground.ImpactPoint.Z + ExitStepHeight + TestHalf;
        FHitResult Wall;
        if (P.World->SweepSingleByChannel(Wall, From, To, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(R * .85f, TestHalf), Solid)) continue;
        if (!Goes(Place, Ground, C.bFine)) continue;
        OutPlace = Place;
        OutMoved = float(C.Way);
        OutGroup = C.Group;
        return true;
    }
    return false;
}

bool ExitTopCarries(const FExitProbe& P, const FVector& At, float TopZ, const FCollisionQueryParams& Solid)
{
    int32 Found = 0;
    for (const FVector2D& Off : {FVector2D(20., 0.), FVector2D(-20., 0.), FVector2D(0., 20.), FVector2D(0., -20.)})
    {
        FHitResult Look;
        if (P.World->LineTraceSingleByChannel(Look, FVector(At.X + Off.X, At.Y + Off.Y, TopZ + 30.f), FVector(At.X + Off.X, At.Y + Off.Y, TopZ - 12.f), ECC_Pawn, Solid)
            && !Look.bStartPenetrating && FMath::Abs(float(Look.ImpactPoint.Z) - TopZ) <= 12.f) ++Found;
    }
    return Found >= 3;
}

template <typename TFloor>
bool FindRubblePlace(const FExitProbe& P, TFloor&& Floor, float Side, const FVector2D& Door, float MaxOff, FVector& OutPlace, float& OutMoved, int32& OutWhere,
    const UPrimitiveComponent*& OutOn, float& OutFloorZ)
{
    FHitResult Under;
    if (!Floor(P.Model.GetLocation(), Under)) return false;
    const float BaseZ = float(Under.ImpactPoint.Z);
    struct FCandidate { FVector2D At; double Way; int32 Group; };
    TArray<FCandidate> Candidates;
    const float R = P.Radius;
    for (const float Off : {R + 2.f, R + 10.f, R + 18.f, R + 45.f, R + 80.f, R + 120.f, R + 165.f, ExitReach})
    {
        if (Off > MaxOff) break;
        const double X = P.Body.X + Off, Y = P.Body.Y + Off;
        for (double A = -P.Body.X; A <= P.Body.X + .5; A += 30.)
        {
            Candidates.Add({FVector2D(A, Side * Y), 0., 0});
            Candidates.Add({FVector2D(A, -Side * Y), 0., 2});
        }
        for (double B = -Y; B <= Y + .5; B += 30.)
        {
            Candidates.Add({FVector2D(-X, B), 0., 0});
            Candidates.Add({FVector2D(X, B), 0., 1});
        }
    }
    for (FCandidate& C : Candidates) C.Way = FVector2D::Distance(C.At, Door);
    Candidates.Sort([](const FCandidate& A, const FCandidate& B) { return A.Group != B.Group ? A.Group < B.Group : A.Way < B.Way; });
    FCollisionQueryParams Clear(SCENE_QUERY_STAT(PalmExitRubble), false, P.Car);
    Clear.AddIgnoredActor(P.Hero);
    const FCollisionQueryParams Solid = ExitSolidQuery(P);
    const FVector2D Inside(FMath::Max(0., P.Hull.X - R), FMath::Max(0., P.Hull.Y - R));
    const float TestHalf = FMath::Max(R * .85f, P.Half - ExitStepHeight * .5f);
    int32 NoTop = 0, Sunk = 0, Steep = 0, NotAPiece = 0, High = 0, Narrow = 0, Taken = 0, Walled = 0;
    for (const FCandidate& C : Candidates)
    {
        FVector Place = P.Model.TransformPosition(FVector(C.At.X, C.At.Y, 0));
        FHitResult Top;
        if (!P.World->LineTraceSingleByChannel(Top, FVector(Place.X, Place.Y, BaseZ + ExitRubbleUp + 110.f), FVector(Place.X, Place.Y, BaseZ - 60.f), ECC_Pawn, Solid)) { ++NoTop; continue; }
        if (Top.bStartPenetrating) { ++Sunk; continue; }
        if (Top.ImpactNormal.Z < ExitRubbleFlat) { ++Steep; continue; }

        const UPrimitiveComponent* On = Top.GetComponent();
        if (!On || Cast<APawn>(Top.GetActor()) || On->GetCollisionObjectType() == ECC_WorldStatic) { ++NotAPiece; continue; }
        const float TopZ = float(Top.ImpactPoint.Z);
        if (TopZ > BaseZ + ExitRubbleUp || TopZ < BaseZ - 50.f) { ++High; continue; }
        if (!ExitTopCarries(P, Place, TopZ, Solid)) { ++Narrow; continue; }
        Place.Z = TopZ + P.Half + 4.f;
        if (P.World->OverlapBlockingTestByChannel(Place, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(R, P.Half), Clear)) { ++Taken; continue; }

        FVector From = P.Model.TransformPosition(FVector(FMath::Clamp(C.At.X, -Inside.X, Inside.X), FMath::Clamp(C.At.Y, -Inside.Y, Inside.Y), 0));
        FVector To = Place;
        From.Z = To.Z = FMath::Max(TopZ, P.RoofZ) + ExitStepHeight + TestHalf;
        FHitResult Wall;
        if (P.World->SweepSingleByChannel(Wall, From, To, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(R * .85f, TestHalf), Solid)) { ++Walled; continue; }
        OutPlace = Place;
        OutMoved = float(C.Way);
        OutWhere = 1;
        OutOn = On;
        OutFloorZ = TopZ;
        return true;
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_EXITPLAN2 rubble=none within_cm=%.0f tried=%d no_top=%d sunk=%d steep=%d not_a_piece=%d high=%d narrow=%d taken=%d walled=%d"),
        MaxOff, Candidates.Num(), NoTop, Sunk, Steep, NotAPiece, High, Narrow, Taken, Walled);
    return false;
}

bool FindCarTopPlace(const FExitProbe& P, FVector& OutPlace, int32& OutWhere, bool& bOutOff, const UPrimitiveComponent*& OutOn, float& OutFloorZ)
{
    struct FTop { double X, Y; int32 Where; };
    const double End = FMath::Max(0., P.Hull.X - P.Radius * .5);
    const double RoofX = FMath::Clamp(double(P.RoofX), -End, End);
    TArray<FTop> Tops = {{RoofX, 0., 2}, {-End, 0., 4}, {End, 0., 3}};
    for (const double Y : {0., P.Hull.Y * .5, -P.Hull.Y * .5})
        for (double X = -End; X <= End + .5; X += 40.)
            Tops.Add({X, Y, FMath::Abs(X - RoofX) <= 45. ? 2 : X < RoofX ? 4 : 3});
    FCollisionQueryParams Clear(SCENE_QUERY_STAT(PalmExitTop), false, P.Car);
    Clear.AddIgnoredActor(P.Hero);
    const FCollisionQueryParams Solid = ExitSolidQuery(P);
    const float TestHalf = FMath::Max(P.Radius * .85f, P.Half - ExitStepHeight * .5f);
    bool bAny = false;
    int32 Covered = 0, Taken = 0;
    for (const FTop& T : Tops)
    {
        FVector Place = P.Model.TransformPosition(FVector(T.X, T.Y, 0));
        float Top = T.Where == 2 ? P.RoofZ : P.TopZ;
        int32 Where = T.Where;
        const UPrimitiveComponent* On = nullptr;
        FHitResult Lies;
        if (P.World->LineTraceSingleByChannel(Lies, FVector(Place.X, Place.Y, Top + ExitRubbleUp), FVector(Place.X, Place.Y, Top + 1.f), ECC_Pawn, Solid))
        {

            On = Lies.GetComponent();
            if (Lies.bStartPenetrating || Lies.ImpactNormal.Z < ExitRubbleFlat || !On || Cast<APawn>(Lies.GetActor()) || On->GetCollisionObjectType() == ECC_WorldStatic
                || !ExitTopCarries(P, Place, float(Lies.ImpactPoint.Z), Solid)) { ++Covered; continue; }
            Top = float(Lies.ImpactPoint.Z);
            Where = 1;
        }
        Place.Z = Top + P.Half + 4.f;
        if (P.World->OverlapBlockingTestByChannel(Place, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(P.Radius, P.Half), Clear)) { ++Taken; continue; }
        bool bOff = false;
        for (int32 D = 0; D < 8 && !bOff; ++D)
        {
            const double Angle = D * UE_DOUBLE_PI / 4.;
            const FVector2D Dir(FMath::Cos(Angle), FMath::Sin(Angle));
            double Reach = 1.e6;
            if (FMath::Abs(Dir.X) > 1.e-3) Reach = FMath::Min(Reach, ((Dir.X > 0. ? P.Body.X : -P.Body.X) - T.X) / Dir.X);
            if (FMath::Abs(Dir.Y) > 1.e-3) Reach = FMath::Min(Reach, ((Dir.Y > 0. ? P.Body.Y : -P.Body.Y) - T.Y) / Dir.Y);
            Reach += P.Radius * 2. + 20.;
            FVector From = Place, To = Place + P.Model.TransformVectorNoScale(FVector(Dir.X, Dir.Y, 0)).GetSafeNormal2D() * Reach;
            From.Z = To.Z = Top + ExitStepHeight + TestHalf;
            FHitResult Wall;
            bOff = !P.World->SweepSingleByChannel(Wall, From, To, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(P.Radius * .85f, TestHalf), Solid);
        }
        if (!bAny || bOff)
        {
            OutPlace = Place;
            OutWhere = Where;
            bOutOff = bOff;
            OutOn = Where == 1 ? On : nullptr;
            OutFloorZ = Where == 1 ? Top : 0.f;
            bAny = true;
        }
        if (bOff) break;
    }
    if (!bAny) UE_LOG(LogTemp, Display, TEXT("PALM_EXITPLAN2 car_top=none tried=%d covered=%d taken=%d"), Tops.Num(), Covered, Taken);
    return bAny;
}

void FindLeastBadPlace(const FExitProbe& P, const TCHAR* Id, const TCHAR* When, const FVector2D& Door, FVector& OutPlace, float& OutMoved, int32& OutWhere,
    const UPrimitiveComponent*& OutOn, float& OutFloorZ)
{
    struct FSpot { FVector2D At; float Off; bool bOnCar; };
    TArray<FSpot> Spots;
    const float R = P.Radius;
    const double End = FMath::Max(0., P.Hull.X - R * .5);
    const double RoofX = FMath::Clamp(double(P.RoofX), -End, End);
    for (const double Y : {0., P.Hull.Y * .5, -P.Hull.Y * .5})
        for (double X = -End; X <= End + .5; X += 40.) Spots.Add({FVector2D(X, Y), 0.f, true});
    for (const float Off : {R + 2.f, R + 18.f, R + 45.f, R + 80.f, R + 120.f, R + 165.f, ExitReach, 330.f, 420.f, 510.f, 600.f})
    {
        const double X = P.Body.X + Off, Y = P.Body.Y + Off;
        for (double A = -P.Body.X; A <= P.Body.X + .5; A += 40.) { Spots.Add({FVector2D(A, Y), Off, false}); Spots.Add({FVector2D(A, -Y), Off, false}); }
        for (double B = -Y; B <= Y + .5; B += 40.) { Spots.Add({FVector2D(-X, B), Off, false}); Spots.Add({FVector2D(X, B), Off, false}); }
    }
    FCollisionQueryParams Clear(SCENE_QUERY_STAT(PalmExitLeastBad), false, P.Car);
    Clear.AddIgnoredActor(P.Hero);
    const FCollisionShape Body = FCollisionShape::MakeCapsule(R, P.Half);
    const float SkyZ = P.RoofZ + 3000.f, DeepZ = P.TopZ - 700.f;
    bool bAny = false;
    double Best = 0.;
    int32 NoTop = 0, Sunk = 0, Other = 0, Taken = 0, Hangs = 0;
    float BestFlat = 1.f, BestOff = 0.f;
    bool bBestWalk = false;
    for (const FSpot& S : Spots)
    {
        const FVector World = P.Model.TransformPosition(FVector(S.At.X, S.At.Y, 0));
        float TopZ = 0.f, Flat = 1.f;
        int32 Where = 0;
        const UPrimitiveComponent* On = nullptr;
        FHitResult Top;
        const bool bHit = P.World->LineTraceSingleByChannel(Top, FVector(World.X, World.Y, SkyZ), FVector(World.X, World.Y, DeepZ), ECC_Pawn, Clear);
        if (bHit && Top.bStartPenetrating) { ++Sunk; continue; }
        const bool bCabin = FMath::Abs(S.At.X - RoofX) <= 45.;
        const float CarTop = bCabin ? P.RoofZ : P.TopZ;
        if (S.bOnCar && (!bHit || float(Top.ImpactPoint.Z) <= CarTop + 1.f))
        {
            TopZ = CarTop;
            Where = bCabin ? 2 : S.At.X < RoofX ? 4 : 3;
        }
        else
        {
            if (!bHit) { ++NoTop; continue; }
            if (Cast<APawn>(Top.GetActor())) { ++Other; continue; }
            TopZ = float(Top.ImpactPoint.Z);
            Flat = FMath::Clamp(float(Top.ImpactNormal.Z), 0.f, 1.f);
            On = Top.GetComponent();
            Where = On && On->GetCollisionObjectType() != ECC_WorldStatic ? 1 : 0;
        }
        const float Lift = 4.f + FMath::Min(60.f, R * (1.f / FMath::Max(Flat, .35f) - 1.f));
        FVector Place(World.X, World.Y, TopZ + P.Half + Lift);
        bool bFree = false;
        for (const float More : {0.f, 20.f, 45.f, 80.f})
        {
            if (Where >= 2 && More > 0.f) break;
            Place.Z = TopZ + P.Half + Lift + More;
            if (!P.World->OverlapBlockingTestByChannel(Place, FQuat::Identity, ECC_Pawn, Body, Clear)) { bFree = true; break; }
        }
        if (!bFree) { ++Taken; continue; }

        bool bWalk = Where >= 2;
        if (!bWalk)
        {
            FHitResult Rest;
            const FVector Down(Place.X, Place.Y, TopZ + P.Half - 60.f);
            if (P.World->SweepSingleByChannel(Rest, Place, Down, FQuat::Identity, ECC_Pawn, Body, Clear) && !Rest.bStartPenetrating)
            {
                Place.Z = Rest.Location.Z + 2.15;
                bWalk = Rest.ImpactNormal.Z >= .72 && float(Place.Z) - P.Half - TopZ <= 40.f;
            }
        }
        if (!bWalk) ++Hangs;
        const double Score = FMath::Abs(double(TopZ) - double(P.RoofZ)) + .6 * S.Off + 400. * (1. - Flat) + (bWalk ? 0. : 2000.);
        if (bAny && Score >= Best) continue;
        bAny = true;
        Best = Score;
        OutPlace = Place;
        OutWhere = Where;
        OutOn = Where == 1 ? On : nullptr;
        OutFloorZ = Where == 1 ? TopZ : 0.f;
        BestFlat = Flat;
        BestOff = S.Off;
        bBestWalk = bWalk;
    }
    if (!bAny)
    {
        const FVector Mid = P.Model.TransformPosition(FVector(RoofX, 0, 0));
        FVector Place(Mid.X, Mid.Y, P.RoofZ + P.Half + 4.f);
        for (int32 Step = 0; Step < 160; ++Step, Place.Z += 25.f)
            if (!P.World->OverlapBlockingTestByChannel(Place, FQuat::Identity, ECC_Pawn, Body, Clear)) break;
        OutPlace = Place;
        OutWhere = 0;
        OutOn = nullptr;
        OutFloorZ = 0.f;
    }
    OutMoved = float(FVector2D::Distance(FVector2D(P.Model.InverseTransformPosition(OutPlace)), Door));
    UE_LOG(LogTemp, Display, TEXT("PALM_EXITPLAN3 id=%s at=%s least_bad=%s where=%s place=%.1f,%.1f,%.1f feet_above_roof_cm=%.0f from_body_cm=%.0f flat=%.2f walk=%d moved_cm=%.0f tried=%d no_top=%d sunk=%d other=%d taken=%d no_walk=%d"),
        Id, When, bAny ? TEXT("top") : TEXT("above"), ExitWhereName(OutWhere), OutPlace.X, OutPlace.Y, OutPlace.Z, float(OutPlace.Z) - P.Half - P.RoofZ, BestOff, BestFlat, bBestWalk ? 1 : 0, OutMoved,
        Spots.Num(), NoTop, Sunk, Other, Taken, Hangs);
}

TWeakObjectPtr<const AActor> GRideEndRefused;
void ExitBlockers(const FExitProbe& P, const FVector& Point, int32& OutWalkers, int32& OutSolid);
int32 AskWalkersAside(const FExitProbe& P, const FVector& Point, TMap<TWeakObjectPtr<const AActor>, FVector>& Steps);

// The dead and those the game has already put elsewhere leave the car at once,
// wherever that is. Everybody else gets out on his own feet or stays in his seat.
bool GExitForced = false;
constexpr float ExitBeside = 25.f;          // a place this near to the one at the door is still at the door
constexpr float ExitWaits = 2.5f;           // so long he waits for somebody to step aside

TWeakObjectPtr<const AActor> GExitAsks;     // the car whose driver waits in his seat for them,
double GExitAsksUntil = -1.;                // and until when
TMap<TWeakObjectPtr<const AActor>, FVector> GExitAskSteps;
TArray<FVector> GExitAskAt;               // where he asks them away from, and when he last looked whether the way is free: that is not looked at in every frame
double GExitLooked = -1.;

// The last of his way beside the car: the whole of him, over whatever he can step over.
bool LastStepIsFree(const FExitProbe& P, uint8 Mask, float Side, const FVector& Place, FString* Met = nullptr)
{
    FCollisionQueryParams Solid = ExitSolidQuery(P);
    Solid.IgnoreMask = Mask;
    const float Tall = FMath::Max(P.Radius * .85f, P.Half - ExitStepHeight * .5f);
    const FVector At = P.Model.InverseTransformPosition(Place);
    FVector From = P.Model.TransformPosition(FVector(At.X, Side * FMath::Min(Side * At.Y, P.Body.Y + P.Radius * .85), At.Z)), To = Place;
    From.Z = To.Z = Place.Z - P.Half - 4. + ExitStepHeight + Tall;
    FHitResult Hit;
    if (!P.World->SweepSingleByChannel(Hit, From, To, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(P.Radius * .85f, Tall), Solid)) return true;
    if (Met) *Met = GetNameSafe(Hit.GetActor());
    return false;
}

// Where he is between two pictures of the way out, joint by joint. Low: a shoe or a shin, which steps over a kerb.
struct FExitMark { FVector At; float Radius; bool bLow; uint8 Lot; };      // Lot: 0 trunk, 1 2 thighs, 3 4 arms, 5 6 shins and shoes, 7 8 soles, and those only against other cars
constexpr int32 ExitLots = 9;
void MarkBody(UPoseableMeshComponent& Man, const FTransform& Model, TArray<FExitMark>& Out)
{
    Out.Reset();
    const FTransform Root = Man.GetRelativeTransform() * Model;
    const auto Bone = [&](FName Name) { return Root.TransformPosition(Man.GetBoneLocationByName(Name, EBoneSpaces::ComponentSpace)); };
    uint8 Lot = 0;
    const auto Add = [&Out, &Lot](const FVector& At, float Radius, bool bLow = false) { Out.Add(FExitMark{At, Radius, bLow, uint8(bLow ? Lot + 4 : Lot)}); };       // the upper marks and the shin are 8 mm wider than he is: he bends and swerves between them
    Add(Bone(TEXT("head")) + FVector(0., 0., 7.), 11.f);
    Add(Bone(TEXT("neck_01")), 8.f);
    Add(Bone(TEXT("spine_04")), 13.f);
    Add(Bone(TEXT("spine_02")), 13.f);
    Add(Bone(TEXT("pelvis")), 13.f);
    for (const bool bLeft : {true, false})
    {
        const auto Of = [&](const TCHAR* L, const TCHAR* R) { return Bone(bLeft ? L : R); };
        const FVector Thigh = Of(TEXT("thigh_l"), TEXT("thigh_r")), Knee = Of(TEXT("calf_l"), TEXT("calf_r")), Ankle = Of(TEXT("foot_l"), TEXT("foot_r")), Ball = Of(TEXT("ball_l"), TEXT("ball_r"));
        Lot = bLeft ? 1 : 2;
        Add(Thigh * .7 + Knee * .3, 9.3f);
        Add(Thigh * .35 + Knee * .65, 9.3f);
        Add(Knee, 8.3f);
        Add(Knee * .75 + Ankle * .25, 7.8f, true);
        Add(Knee * .63 + Ankle * .37, 7.1f, true);             // these two: so that no thin post fits between
        Add((Knee + Ankle) * .5, 7.3f, true);
        Add(Knee * .37 + Ankle * .63, 6.3f, true);
        Add(Knee * .25 + Ankle * .75, 6.f, true);
        Add(Knee * .13 + Ankle * .87, 5.1f, true);
        Add(Ankle, 5.1f, true);
        Add((Ankle + Ball) * .5, 4.4f, true);
        Add(Ball + FVector(0., 0., 3.5), 5.f, true);        // as wide as the shoe; flat on the ground it clears it by 2 mm
        Add(Ball, 5.8f, true);                                  // over another car he clears it by what he swerves between two pictures; the street it only treads on
        Out.Last().Lot += 2;
        Add(Ball + (Ball - Ankle).GetSafeNormal2D() * 6. + FVector(0., 0., 3.), 3.5f, true);
        const FVector Shoulder = Of(TEXT("upperarm_l"), TEXT("upperarm_r")), Elbow = Of(TEXT("lowerarm_l"), TEXT("lowerarm_r")), Wrist = Of(TEXT("hand_l"), TEXT("hand_r"));
        Lot = bLeft ? 3 : 4;
        Add(Shoulder, 6.8f);
        Add((Shoulder + Elbow) * .5, 6.3f);
        Add(Elbow, 5.8f);
        Add((Elbow * 2. + Wrist) * (1. / 3.), 5.8f);
        Add((Elbow + Wrist * 2.) * (1. / 3.), 5.3f);
        Add(Wrist, 6.8f);
        Add(Wrist + (Wrist - Elbow).GetSafeNormal() * 9., 3.f);
    }
}

struct FExitSide
{
    const TCHAR* Why = TEXT("-");
    float Door = -1.f, Head = 400.f, Room = ExitReach;
    FVector Point = FVector::ZeroVector;
    FString Met;
    bool bWalkers = false;
};

// Why he does not get out on that side, and how much room there is.
template <typename TFloor, typename TWay>
FExitSide LookAtExitSide(const APalmVehicle& Car, const ACharacter* Hero, const FExitProbe& P, TFloor&& Floor, TWay&& WayIsFree, float Side, float DoorX, float Width, bool bLift, bool bHangs)
{
    FExitSide Out;
    const uint8 Mask = UPalmHotelLobby::Lets(Car);
    FCollisionQueryParams Solid = ExitSolidQuery(P);
    Solid.IgnoreMask = Mask;
    Out.Point = OffOwnBox(P.Own, P.Box, P.Radius, P.Model.TransformPosition(FVector(DoorX, Side * Width, 0.)));
    FHitResult Ground, Hit;
    const bool bFloor = Floor(Out.Point, Ground) && Ground.ImpactNormal.Z >= .65f && FMath::Abs(Ground.ImpactPoint.Z - Out.Point.Z) <= 75.f;
    const double GroundZ = bFloor ? Ground.ImpactPoint.Z : Out.Point.Z;
    Out.Point.Z = GroundZ + P.Half + 4.;
    const FVector Low(Out.Point.X, Out.Point.Y, GroundZ + 45.);
    if (P.World->LineTraceSingleByChannel(Hit, Low, Low + FVector(0., 0., 355.), ECC_Pawn, Solid)) Out.Head = Hit.bStartPenetrating ? 0.f : float(Hit.ImpactPoint.Z - GroundZ);
    const FVector Edge = P.Model.TransformPosition(FVector(DoorX, Side * (P.Body.Y - 12.), 0.)), Far = P.Model.TransformPosition(FVector(DoorX, Side * (P.Body.Y + ExitReach), 0.));
    if (P.World->SweepSingleByChannel(Hit, FVector(Edge.X, Edge.Y, Out.Point.Z), FVector(Far.X, Far.Y, Out.Point.Z), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(12.f), Solid))
        Out.Room = FMath::Clamp(Hit.Distance, 0.f, ExitReach);
    int32 Walkers = 0, Blocks = 0;
    ExitBlockers(P, Out.Point, Walkers, Blocks);
    if (bLift) Out.Door = LiftRises(Car, Hero, P.Model, Side, &Out.Met);
    if (bLift && Out.Door < 1.f) Out.Why = TEXT("door");
    else if (!bFloor) Out.Why = TEXT("floor");
    else if ((bLift || bHangs) && !WayIsFree(Side, Out.Point, &Out.Met)) Out.Why = TEXT("path");
    else if (Blocks > 0) Out.Why = TEXT("landing");
    else
    {
        Out.bWalkers = Walkers > 0 || !Out.Met.IsEmpty() || (bLift && !LiftRoom(Car, Hero, P.Model, Side));
        Out.Why = Out.bWalkers ? TEXT("walkers") : TEXT("landing");
    }
    return Out;
}

// One line for whoever reads the log, and one for the player.
void TellExitRefused(const APalmVehicle& Car, const TCHAR* Id, const TCHAR* At, bool bLift, const FExitSide& Left, const FExitSide& Right, ACharacter* Hero, bool bHangs)
{
    const auto Name = [](const FExitSide& S) { return S.Met.IsEmpty() ? FString(TEXT("-")) : S.Met; };
    const FVector Here = Car.GetActorLocation();
    UE_LOG(LogTemp, Display, TEXT("%s id=%s at=%s left=%s right=%s door=%.2f,%.2f head_cm=%.0f,%.0f side_cm=%.0f,%.0f hit=%s,%s speed_kmh=%.1f t=%.3f car=%.1f,%.1f,%.1f yaw=%.1f hangs=%d"),
        bLift ? TEXT("PALM_LIFT_REFUSED") : TEXT("PALM_EXIT_REFUSED"), Id, At, Left.Why, Right.Why, Left.Door, Right.Door, Left.Head, Right.Head, Left.Room, Right.Room,
        *Name(Left), *Name(Right), Car.GetSpeedKmh(), Car.GetWorld()->GetTimeSeconds(), Here.X, Here.Y, Here.Z, Car.GetActorRotation().Yaw, bHangs ? 1 : 0);
    if (auto* Man = Cast<AGulfCharacter>(Hero))
        Man->Feedback(Left.bWalkers || Right.bWalkers ? (PalmText::Chinese() ? TEXT("有人挡着门，请再按一次 F") : TEXT("Someone is in the way. Press F again"))
            : bHangs && FCString::Strcmp(Left.Why, TEXT("floor")) == 0 && FCString::Strcmp(Right.Why, TEXT("floor")) == 0
            ? (PalmText::Chinese() ? TEXT("车架得太高，请踩油门或倒车，先把车开下来") : TEXT("Too high to get out. Drive or back the car down first"))
            : (PalmText::Chinese() ? TEXT("这里下不了车，请往前开一点") : TEXT("No room to get out. Drive on a little")), 2.2f);
}

float ExitWayRound(const FVector& A, const FVector& B, const FVector2D& Half, float Side, bool bOnTop, TArray<FVector>& Out)
{
    Out.Reset();
    Out.Add(A);
    const FVector2D A2(A), B2(B);
    const bool bInside = FMath::Abs(A2.X) < Half.X && FMath::Abs(A2.Y) < Half.Y;
    const FVector2D From = bInside ? FVector2D(A2.X, Side * Half.Y) : A2;
    if (bOnTop)
    {
        if (bInside) Out.Add(FVector(From.X, From.Y, A.Z));
        Out.Add(FVector(From.X, From.Y, B.Z));
    }
    else
    {
        if (bInside) Out.Add(FVector(From.X, From.Y, 0.));
        if (CrossesBody(From, B2, Half))
        {
            const double W = 2. * Half.Y, L = 2. * Half.X, Round = 2. * (W + L);
            const auto OnEdge = [&Half](const FVector2D& P)
            {
                FVector2D Q(FMath::Clamp(P.X, -Half.X, Half.X), FMath::Clamp(P.Y, -Half.Y, Half.Y));
                if (FMath::Abs(Q.X) < Half.X && FMath::Abs(Q.Y) < Half.Y)
                {
                    if (Half.X - FMath::Abs(Q.X) < Half.Y - FMath::Abs(Q.Y)) Q.X = Q.X < 0. ? -Half.X : Half.X;
                    else Q.Y = Q.Y < 0. ? -Half.Y : Half.Y;
                }
                return Q;
            };
            const auto Along = [&](const FVector2D& P)
            {
                if (P.X >= Half.X - .01) return P.Y + Half.Y;
                if (P.Y >= Half.Y - .01) return W + (Half.X - P.X);
                if (P.X <= -Half.X + .01) return W + L + (Half.Y - P.Y);
                return 2. * W + L + (P.X + Half.X);
            };
            const auto At = [&](double S)
            {
                S = FMath::Fmod(S + 4. * Round, Round);
                if (S <= W) return FVector2D(Half.X, S - Half.Y);
                S -= W;
                if (S <= L) return FVector2D(Half.X - S, Half.Y);
                S -= L;
                if (S <= W) return FVector2D(-Half.X, Half.Y - S);
                S -= W;
                return FVector2D(-Half.X + S, -Half.Y);
            };
            const FVector2D Leave = OnEdge(From), Arrive = OnEdge(B2);
            const double S0 = Along(Leave), Forward = FMath::Fmod(Along(Arrive) - S0 + Round, Round);
            const double Turn = Forward <= Round * .5 ? 1. : -1., Walked = Turn > 0. ? Forward : Round - Forward;
            TArray<double> Corners;
            for (const double C : {0., W, W + L, 2. * W + L})
            {
                const double D = FMath::Fmod((C - S0) * Turn + 4. * Round, Round);
                if (D > .5 && D < Walked - .5) Corners.Add(D);
            }
            Corners.Sort();
            if (!Leave.Equals(From, .5)) Out.Add(FVector(Leave.X, Leave.Y, 0.));
            for (const double D : Corners) { const FVector2D C = At(S0 + Turn * D); Out.Add(FVector(C.X, C.Y, 0.)); }
            if (!Arrive.Equals(B2, .5)) Out.Add(FVector(Arrive.X, Arrive.Y, 0.));
        }
    }
    Out.Add(B);
    if (!bOnTop)
    {
        double Flat = 0., Walked = 0.;
        for (int32 I = 1; I < Out.Num(); ++I) Flat += FVector::Dist2D(Out[I - 1], Out[I]);
        for (int32 I = 1; I + 1 < Out.Num(); ++I)
        {
            Walked += FVector::Dist2D(Out[I - 1], Out[I]);
            Out[I].Z = FMath::Lerp(A.Z, B.Z, Flat > 1. ? Walked / Flat : 1.);
        }
    }
    float Length = 0.f;
    for (int32 I = 1; I < Out.Num(); ++I) Length += float(FVector::Dist(Out[I - 1], Out[I]));
    return Length;
}

void ExitBlockers(const FExitProbe& P, const FVector& Point, int32& OutWalkers, int32& OutSolid)
{
    OutWalkers = OutSolid = 0;
    TArray<FOverlapResult> Found;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmExitBlockers), false, P.Car);
    Query.AddIgnoredActor(P.Hero);
    P.World->OverlapMultiByChannel(Found, Point, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(P.Radius, P.Half), Query);
    for (const FOverlapResult& One : Found)
    {
        if (!One.bBlockingHit) continue;
        if (Cast<APalmPed>(One.GetActor())) ++OutWalkers; else ++OutSolid;
    }
}

int32 AskWalkersAside(const FExitProbe& P, const FVector& Point, TMap<TWeakObjectPtr<const AActor>, FVector>& Steps)
{
    int32 Asked = 0;

    const FVector2D Local(P.Model.InverseTransformPosition(Point));
    const FVector2D OnBody(FMath::Clamp(Local.X, -P.Body.X, P.Body.X), FMath::Clamp(Local.Y, -P.Body.Y, P.Body.Y));
    FVector2D Out2 = (Local - OnBody).GetSafeNormal();
    if (Out2.IsNearlyZero()) Out2 = FVector2D(0., Local.Y < 0. ? -1. : 1.);
    const FVector2D Back2 = FMath::Abs(Out2.Y) >= FMath::Abs(Out2.X) ? FVector2D(-1., 0.) : FVector2D(0., Local.Y < 0. ? -1. : 1.);
    const FVector Out = P.Model.TransformVectorNoScale(FVector(Out2.X, Out2.Y, 0.)).GetSafeNormal2D();
    const FVector Back = P.Model.TransformVectorNoScale(FVector(Back2.X, Back2.Y, 0.)).GetSafeNormal2D();
    for (TActorIterator<APalmPed> It(P.World); It; ++It)
    {
        APalmPed* Ped = *It;
        if (!IsValid(Ped) || !Ped->IsAvailable()) continue;
        const FVector At = Ped->GetActorLocation();
        const float PedRadius = Ped->GetCapsuleComponent()->GetScaledCapsuleRadius(), PedHalf = Ped->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
        const float Need = P.Radius + PedRadius + 14.f;
        if (FMath::Abs(At.Z - Point.Z) > P.Half + PedHalf || FVector::DistSquared2D(At, Point) > FMath::Square(Need)) continue;
        const FVector Away = (At - Point).GetSafeNormal2D(16.);
        FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmExitAside), false, Ped);
        Query.AddIgnoredActor(P.Hero);
        const auto Free = [&](const FVector& Way)
        {
            FHitResult Hit;
            return !P.World->SweepSingleByChannel(Hit, At + FVector(0, 0, 8), At + FVector(0, 0, 8) + Way * 70.f, FQuat::Identity, ECC_Pawn,
                FCollisionShape::MakeCapsule(PedRadius * .9f, PedHalf - 8.f), Query);
        };
        FVector Step = FVector::ZeroVector;
        if (const FVector* Kept = Steps.Find(Ped)) if (Free(*Kept)) Step = *Kept;
        if (Step.IsNearlyZero())
        {
            const FVector Tries[] = {Out * .8 + Back * .6, Out, Back, Out * .8 - Back * .6, -Back, Away};
            for (const FVector& Try : Tries)
            {
                if (Try.IsNearlyZero() || (!Away.IsNearlyZero() && FVector::DotProduct(Try, Away) < -.2) || !Free(Try)) continue;
                Step = Try;
                break;
            }
            if (Step.IsNearlyZero()) Step = Away.IsNearlyZero() ? Out : Away;
            Steps.Add(Ped, Step);
        }
        Ped->AddMovementInput(Step, 3.f, true);
        ++Asked;
    }
    return Asked;
}
}

bool APalmVehicle::HasBoardingLegs() const
{
    return Road.bPalmettoPrototype && CabinRow->bLegPath && BoardingLegs[0].Femur>1.f && BoardingLegs[0].Shin>1.f &&
        BoardingLegs[1].Femur>1.f && BoardingLegs[1].Shin>1.f;
}

void APalmVehicle::PrepareSeatedLeg(int32 Leg, const FVector& Pedal)
{
    const auto& Names = LegBones[Leg];
    auto& Rig = BoardingLegs[Leg];
    Rig = {};
    if (Rider->GetBoneIndex(Names.Hip)==INDEX_NONE || Rider->GetBoneIndex(Names.Knee)==INDEX_NONE ||
        Rider->GetBoneIndex(Names.Ankle)==INDEX_NONE || Rider->GetBoneIndex(Names.Toe)==INDEX_NONE) return;
    const auto Ref = [this](FName Name){return Rider->GetBoneTransformByName(Name,EBoneSpaces::ComponentSpace);};
    const FTransform A=Ref(Names.Hip), B=Ref(Names.Knee), C=Ref(Names.Ankle);
    const FVector Femur=B.GetLocation()-A.GetLocation(), Shin=C.GetLocation()-B.GetLocation();
    Rig.Femur=Femur.Size();
    Rig.Shin=Shin.Size();

    const FVector Normal=FVector::CrossProduct(FVector::YAxisVector,C.GetLocation()-A.GetLocation()).GetSafeNormal();
    Rig.ThighFromPlane=SegmentFrame(Femur,Normal).Inverse()*A.GetRotation();
    Rig.CalfFromPlane=SegmentFrame(Shin,Normal).Inverse()*B.GetRotation();

    const FTransform Root=Rider->GetRelativeTransform();
    FTransform Shoe=C*Root;
    const FVector ToToe=Root.TransformVectorNoScale(Ref(Names.Toe).GetLocation()-C.GetLocation());
    Rig.AnkleToBall=C.InverseTransformPosition(Ref(Names.Toe).GetLocation());

    const auto* Mesh=Cast<USkeletalMesh>(Rider->GetSkinnedAsset());
    const FBoxSphereBounds Bounds=Mesh->GetImportedBounds();
    const float BoundsDepth=C.GetLocation().Z-(Bounds.Origin.Z-Bounds.BoxExtent.Z);

    Rig.RestToeZ=ToToe.Z;
    const float BallDepth=FMath::Clamp(float(1.25-ToToe.Z),6.f,16.f);
    Rig.SoleDepth=BoundsDepth>=6.f && BoundsDepth<=16.f && FMath::Abs(BoundsDepth-BallDepth)<2.f ? BoundsDepth : BallDepth;
    const FVector Forward=FRotator(0,Leg==0 ? -7.f : 7.f,0).Vector();

    const float Yaw=FMath::FindDeltaAngleDegrees(float(ToToe.Rotation().Yaw),float(Forward.Rotation().Yaw));
    Shoe.SetRotation(FQuat(FVector::UpVector,FMath::DegreesToRadians(Yaw))*Shoe.GetRotation());

    Shoe.SetLocation(FVector(Pedal.X,Pedal.Y,CabinRow->FloorZ+Rig.SoleDepth+.5f));
    SeatedFeet[Leg]=Shoe;
    PoseBoardingLeg(Leg,Shoe,Forward,1.f);
}

// How he came up to the coupe as the key was pressed, in the space of the car.
static FVector GCalimaPace = FVector::ZeroVector;

void APalmVehicle::PoseBoardingLeg(int32 Leg, const FTransform& Shoe, const FVector& KneeForward, float Weight)
{
    const auto& Rig=BoardingLegs[Leg];
    if (Weight<=.0001f || Rig.Femur<1.f || Rig.Shin<1.f) return;
    const auto& N=LegBones[Leg];
    const FName Names[]={N.Hip,N.Knee,N.Ankle};
    const int32 Id[]={Rider->GetBoneIndex(N.Hip),Rider->GetBoneIndex(N.Knee),Rider->GetBoneIndex(N.Ankle)};
    const FTransform Before[]={Rider->BoneSpaceTransforms[Id[0]],Rider->BoneSpaceTransforms[Id[1]],Rider->BoneSpaceTransforms[Id[2]]};
    const FTransform Root=Rider->GetRelativeTransform();
    constexpr auto Space=EBoneSpaces::ComponentSpace;
    const FVector Hip=Rider->GetBoneTransformByName(N.Hip,Space).GetLocation();
    const FVector Ray=Root.InverseTransformPosition(Shoe.GetLocation())-Hip;
    const FVector Down=Ray.GetSafeNormal();
    const FVector Forward=Root.InverseTransformVectorNoScale(KneeForward).GetSafeNormal();
    if (Ray.IsNearlyZero()) return;
    FVector Bend=FVector::VectorPlaneProject(Forward,Down);
    if (Bend.SizeSquared()<.015)
    {

        const FVector Up=Root.InverseTransformVectorNoScale(FVector::UpVector);
        const FVector Fallback=FVector::VectorPlaneProject(Up,Down);
        Bend+=Fallback.GetSafeNormal()*.15;
    }
    Bend.Normalize();
    const FVector Hinge=FVector::CrossProduct(Bend,Down).GetSafeNormal();

    const double Reach=FMath::Clamp(Ray.Size(),LegSpan(Rig.Femur,Rig.Shin,142.),LegSpan(Rig.Femur,Rig.Shin,22.));
    const double First=Rig.Femur, Second=Rig.Shin;
    const double Along=(First*First+Reach*Reach-Second*Second)/(2.*Reach);
    const FVector Mid=Down*Along + Bend*FMath::Sqrt(FMath::Max(0.,First*First-Along*Along));
    const FQuat Rotations[]={
        SegmentFrame(Mid,Hinge)*Rig.ThighFromPlane,
        SegmentFrame(Down*Reach-Mid,Hinge)*Rig.CalfFromPlane,
        Root.GetRotation().Inverse()*Shoe.GetRotation()};
    for (int32 I=0;I<3;++I)
    {
        FTransform T=Rider->GetBoneTransformByName(Names[I],Space);
        T.SetRotation(Rotations[I].GetNormalized());
        Rider->SetBoneTransformByName(Names[I],T,Space);
    }
    if (Weight<1.f)
    {
        for (int32 I=0;I<3;++I)
            Rider->BoneSpaceTransforms[Id[I]]=Mix(Before[I],Rider->BoneSpaceTransforms[Id[I]],Weight);
        Rider->MarkRefreshTransformDirty();
    }
}

void APalmVehicle::SeatRider(ACharacter* Character)
{
    USkeletalMeshComponent* Source=Appearance(Character);
    if(!Source || !Source->GetSkeletalMeshAsset()) return;
    const FSeat* Anchors=FindSeat(ModelId);
    if(!Anchors) return;
    Rider=SitDown(*this,*ModelRoot,*Source,Anchors->Pelvis,Anchors->TrunkLean,TEXT("SeatedDriver"));
    if(Kind==EPalmVehicleKind::Bike)
    {
        constexpr auto Space=EBoneSpaces::ComponentSpace;
        FTransform Spine=Rider->GetBoneTransformByName(TEXT("spine_01"),Space);
        const float Lean=ModelId==TEXT("SportBike")?-24.f:-9.f;
        const FQuat Tilt(FVector::XAxisVector,FMath::DegreesToRadians(Lean));
        Spine.SetRotation(Tilt*Spine.GetRotation());
        Rider->SetBoneTransformByName(TEXT("spine_01"),Spine,Space);
    }
    double Apart=.32;       // the knees
    const bool bFits=FPalmDriverFit::Seat(*Rider,GetBodyKey(),Apart);       // before the legs, for it moves the hips
    BoardingLegs[0]={};
    BoardingLegs[1]={};
    bool bLegMarkers=Road.bPalmettoPrototype && CabinRow->bLegPath;
    for (const auto& N : LegBones)
        bLegMarkers=bLegMarkers && Rider->GetBoneIndex(N.Hip)!=INDEX_NONE && Rider->GetBoneIndex(N.Knee)!=INDEX_NONE &&
            Rider->GetBoneIndex(N.Ankle)!=INDEX_NONE && Rider->GetBoneIndex(N.Toe)!=INDEX_NONE;
    if (bLegMarkers)
    {
        PrepareSeatedLeg(0,Anchors->LeftFoot);
        PrepareSeatedLeg(1,Anchors->RightFoot);
    }
    if (ActorHasTag(TEXT("PalmEV")))
    {
        PalmEVTransfer::Plant(Rider.Get(),true,Anchors->LeftFoot);
        PalmEVTransfer::Plant(Rider.Get(),false,Anchors->RightFoot);
    }
    else if (!HasBoardingLegs())
    {
        PlaceLimb(Rider,TEXT("thigh_l"),TEXT("calf_l"),TEXT("foot_l"),Anchors->LeftFoot,KneeWay(Anchors->LeftFoot,Anchors->Pelvis.Z,-Apart));
        PlaceLimb(Rider,TEXT("thigh_r"),TEXT("calf_r"),TEXT("foot_r"),Anchors->RightFoot,KneeWay(Anchors->RightFoot,Anchors->Pelvis.Z,Apart));
    }
    if (bFits) return FPalmDriverFit::Steer(*Rider,GetBodyKey(),0.f);
    PlaceLimb(Rider,TEXT("upperarm_l"),TEXT("lowerarm_l"),TEXT("hand_l"),Anchors->LeftHand,FVector(-.4,-1,-.25));
    PlaceLimb(Rider,TEXT("upperarm_r"),TEXT("lowerarm_r"),TEXT("hand_r"),Anchors->RightHand,FVector(-.4,1,-.25));
    Rider->RefreshBoneTransforms();
}

bool FPalmGuest::Make(AActor& Car, USceneComponent& Root, const FString& Model, ACharacter& Who, bool bAtWheel)
{
    Gone();
    USkeletalMeshComponent* Source = Appearance(&Who);
    const FSeat* Anchors = FindSeat(Model);
    if (!Source || !Source->GetSkeletalMeshAsset() || !Anchors || (!bAtWheel && Anchors->Pelvis.Y > -10.)) return false;       // a seat in the middle has none beside it
    OnActor = Source->GetComponentTransform().GetRelativeTransform(Who.GetActorTransform());

    // Where he sits: the driver's place, or the one on the other side with the hands on the knees.
    const auto Other = [](const FVector& P) { return FVector(P.X, -P.Y, P.Z); };
    UPoseableMeshComponent* Sitting = SitDown(Car, Root, *Source, bAtWheel ? Anchors->Pelvis : Other(Anchors->Pelvis), Anchors->TrunkLean, bAtWheel ? TEXT("SeatedStranger") : TEXT("SeatedGuest"));
    const FPalmPackRow* const Pack = PalmVehicleCabin::FindPackRow(Model);
    double Apart = .32;         // the knees
    const bool bFits = Pack && FPalmDriverFit::Seat(*Sitting, Pack->Body, Apart);       // both front seats of a car are alike
    PlaceLimb(Sitting, TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"), bAtWheel ? Anchors->LeftFoot : Other(Anchors->RightFoot), KneeWay(Anchors->LeftFoot, Anchors->Pelvis.Z, -Apart));
    PlaceLimb(Sitting, TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r"), bAtWheel ? Anchors->RightFoot : Other(Anchors->LeftFoot), KneeWay(Anchors->RightFoot, Anchors->Pelvis.Z, Apart));
    if (bAtWheel)       // there are several of them, behind dark glass
    {
        Sitting->SetCastShadow(false);
        Sitting->SetVisibleInRayTracing(false);
        Sitting->SetComponentTickInterval(.2f);         // he does not move, and every tick works out his skin anew
    }
    if (bFits && bAtWheel) FPalmDriverFit::Steer(*Sitting, Pack->Body, 0.f);
    else
    {
        const auto At = [Sitting](FName Bone) { return Sitting->GetRelativeTransform().TransformPosition(Sitting->GetBoneTransformByName(Bone, EBoneSpaces::ComponentSpace).GetLocation()); };
        PlaceLimb(Sitting, TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l"), bAtWheel ? Anchors->LeftHand : FMath::Lerp(At(TEXT("thigh_l")), At(TEXT("calf_l")), .55) + FVector(0, 0, 11), FVector(-.4, -1, -.25));
        PlaceLimb(Sitting, TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r"), bAtWheel ? Anchors->RightHand : FMath::Lerp(At(TEXT("thigh_r")), At(TEXT("calf_r")), .55) + FVector(0, 0, 11), FVector(-.4, 1, -.25));
    }
    Sitting->RefreshBoneTransforms();
    Body = Sitting;
    Seat = Sitting->GetRelativeTransform();
    Sat = Sitting->GetBoneSpaceTransforms();

    // How he stands: read bone by bone, since what is seen of him may follow another body.
    const FReferenceSkeleton& Ref = Source->GetSkeletalMeshAsset()->GetRefSkeleton();
    const int32 Branches[] = {Ref.FindBoneIndex(TEXT("thigh_l")), Ref.FindBoneIndex(TEXT("thigh_r")), Ref.FindBoneIndex(TEXT("clavicle_l")), Ref.FindBoneIndex(TEXT("clavicle_r"))};
    TArray<FTransform> InMesh;
    InMesh.SetNum(Ref.GetNum()); Stood.SetNum(Ref.GetNum()); Limbs.Init(0, Ref.GetNum());
    for (int32 Bone = 0; Bone < Ref.GetNum(); ++Bone)
    {
        InMesh[Bone] = Source->GetSocketTransform(Ref.GetBoneName(Bone), RTS_Component);
        const int32 Parent = Ref.GetParentIndex(Bone);
        Stood[Bone] = Parent == INDEX_NONE ? InMesh[Bone] : InMesh[Bone].GetRelativeTransform(InMesh[Parent]);
        for (int32 Limb = 0; Limb < 4; ++Limb)
            if (Branches[Limb] != INDEX_NONE && (Bone == Branches[Limb] || Ref.BoneIsChildOf(Bone, Branches[Limb]))) Limbs[Bone] = uint8(Limb + 1);
    }
    StandAt(Who.GetActorLocation(), Who.GetActorRotation().Yaw);
    return true;
}

void FPalmGuest::StandAt(const FVector& Capsule, double Yaw)
{
    if (Body.IsValid()) Door = (OnActor * FTransform(FRotator(0., Yaw, 0.), Capsule)).GetRelativeTransform(Body->GetAttachParent()->GetComponentTransform());
}

void FPalmGuest::Pose(float In)
{
    UPoseableMeshComponent* Sitting = Body.Get();
    if (!Sitting || Sitting->BoneSpaceTransforms.Num() != Stood.Num() || Sat.Num() != Stood.Num()) return;
    if (In < 1.f && !Sitting->CastShadow)       // out from behind the glass
    {
        Sitting->SetCastShadow(true);
        Sitting->SetVisibleInRayTracing(true);
        Sitting->SetComponentTickInterval(0.f);
    }
    // Over the sill, then down into the seat by that door, and across to the other one if that is where he sits. The leg by the seat goes first, the one by the
    // street last.
    const bool bLeftDoor = Door.GetLocation().Y < 0.;
    const double Across = Door.GetLocation().Y * Seat.GetLocation().Y < 0. ? -2. * Seat.GetLocation().Y : 0.;
    FTransform By = Seat;
    By.AddToTranslation(FVector(0., Across, 0.));
    FTransform Sill = Mix(Door, By, .49f);
    Sill.AddToTranslation(FVector(-4., bLeftDoor ? -8. : 8., -11.));
    FTransform Root = In < .5f ? Mix(Door, Sill, Ramp(In, 0.f, .5f)) : Mix(Sill, By, Ramp(In, .5f, 1.f));
    Root.AddToTranslation(FVector(0., -Across * Ramp(In, .7f, 1.f), 0.));
    Sitting->SetRelativeTransform(Root);
    const float Weights[] = {Ramp(In, .05f, .96f), Ramp(In, .01f, .62f), Ramp(In, .35f, .95f), Ramp(In, .18f, .83f), Ramp(In, .27f, .99f)};
    const int32 Which[] = {0, bLeftDoor ? 2 : 1, bLeftDoor ? 1 : 2, bLeftDoor ? 4 : 3, bLeftDoor ? 3 : 4};
    for (int32 Bone = 0; Bone < Stood.Num(); ++Bone) Sitting->BoneSpaceTransforms[Bone].Blend(Stood[Bone], Sat[Bone], Weights[Which[Limbs[Bone]]]);
    Sitting->MarkRefreshTransformDirty();
    Sitting->RefreshBoneTransforms();
    const float Duck = FMath::Sin(FMath::Clamp(In, 0.f, 1.f) * PI);
    if (Duck >= .001f)
    {
        FTransform Spine = Sitting->GetBoneTransformByName(TEXT("spine_01"), EBoneSpaces::ComponentSpace);
        Spine.SetRotation(FQuat(FVector::XAxisVector, FMath::DegreesToRadians(-Duck * 15.f)) * Spine.GetRotation());
        Sitting->SetBoneTransformByName(TEXT("spine_01"), Spine, EBoneSpaces::ComponentSpace);
        Sitting->RefreshBoneTransforms();
    }
    FPalmBoardNewB::Guest(*Sitting, Door, Stood, Seat, Sat, In);
    if (Was >= 0.f && (Was - .17f) * (In - .17f) < 0.f) FPalmBoardNewB::GuestFit(*Sitting, Door, Stood, In < Was);
    Was = In;
}

void FPalmGuest::Gone()
{
    if (UPoseableMeshComponent* Sitting = Body.Get()) Sitting->DestroyComponent();
    Body = nullptr;
    Was = -1.f;
}

bool APalmVehicle::DoorIsClear(ACharacter* Character, const FVector& Center) const
{
    const auto* Capsule = Character->GetCapsuleComponent();
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmBoardingSpace), false, this);
    Query.AddIgnoredActor(Character);
    Query.IgnoreMask = UPalmHotelLobby::Lets(*this);
    return !GetWorld()->OverlapBlockingTestByChannel(Center, FQuat::Identity, ECC_Pawn,
        FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius(), Capsule->GetScaledCapsuleHalfHeight()), Query);
}

// The body as it is drawn, nose up and right side down, how far its root is off its usual height, and which wheels have ground: front left, front right, rear left, rear right.
template <typename TWheels>
static FString StandsHow(const FTransform& Drawn, const FTransform& Box, float Offset, const TWheels& Wheels)
{
    const FRotator Turned = Drawn.Rotator();
    const FVector Here = Box.GetLocation();
    FString Down;
    for (const auto& Wheel : Wheels) Down += Wheel.SupportNormal.Z > .58f ? TEXT("1") : TEXT("0");
    return FString::Printf(TEXT("tilt_deg=%.1f pitch_deg=%.1f roll_deg=%.1f root_cm=%.1f box_pitch=%.1f box_roll=%.1f wheels=%s at=%.0f,%.0f,%.0f"),
        FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(float(Drawn.TransformVectorNoScale(FVector::UpVector).Z), -1.f, 1.f))), Turned.Pitch, Turned.Roll, Drawn.GetLocation().Z - Here.Z + Offset,
        Box.Rotator().Pitch, Box.Rotator().Roll, *Down, Here.X, Here.Y, Here.Z);
}

bool APalmVehicle::SelectDoor(ACharacter* Character, float Preferred, FVector& OutCenter, float& OutSide) const
{
    // Why the player does not get this door. Those on foot ask all day, and nobody reads that.
    const auto No = [&](float Side, const TCHAR* Why, float Gap)
    {
        static TWeakObjectPtr<const AActor> Car;
        static FString Told[2];
        static double Until[2] = {-1., -1.};
        if (CalimaTransfer::Rehearses || !Cast<AGulfCharacter>(Character)) return;
        const int32 I = Side < 0.f ? 0 : 1;
        const double Now = GetWorld()->GetTimeSeconds();
        if (Car.Get() != this) { Car = this; Until[0] = Until[1] = -1.; }
        if (Now < Until[I] && Now > Until[I] - 1.5 && Told[I] == Why) return;
        Told[I] = Why;
        Until[I] = Now + 1.;
        UE_LOG(LogTemp, Display, TEXT("PALM_DOOR no car=%s side=%s why=%s floor_gap_cm=%.1f out=%d t=%.3f %s"), *ModelId, I == 0 ? TEXT("L") : TEXT("R"), Why, Gap, Driver ? 1 : 0, Now, *StandsHow(ModelRoot->GetComponentTransform(), GetActorTransform(), GroundOffset, RoadWheels));
    };
    const FSeat* Seat = FindSeat(ModelId);
    if (!Seat) return false;
    const auto* Capsule = Character->GetCapsuleComponent();
    // Out of the car he does not end up on a post beside the door: the other door, and from the coupe a place next to it.
    const bool bOut = Driver && Driver == Character;
    FExitProbe Probe;
    Probe.World = GetWorld();
    Probe.Car = this;
    Probe.Hero = Character;
    Probe.Radius = Capsule->GetScaledCapsuleRadius();
    for (const bool bAny : {!bOut || GExitAnyStand, true})
    {
    if (bAny && bOut && !GExitAnyStand && ModelId == TEXT("Calima")) break;
    for (float Side : {Preferred, -Preferred})
    {
        const float Width = Dimensions.Y * .5f + Capsule->GetScaledCapsuleRadius() + (ModelId==TEXT("Calima") ? 27.f : !PackRow && ModelId==TEXT("Meteora") ? 25.f : 18.f);

        const float DoorX=Seat->bHasStand ? Seat->StandX : Road.bPalmettoPrototype ? 21.f : float(Seat->Pelvis.X)-12.f;
        if (ModelId==TEXT("Calima") && !LiftRoom(*this,Character,ModelRoot->GetComponentTransform(),Side)) { No(Side, TEXT("lift"), 0.f); continue; }
        FVector Point = OffOwnBox(Hull->GetComponentTransform(), Hull->GetScaledBoxExtent(), Capsule->GetScaledCapsuleRadius(), ModelRoot->GetComponentTransform().TransformPosition(FVector(DoorX, Side * Width, 0)));
        FHitResult Floor;
        if (!Surface(Point, Floor)) { No(Side, TEXT("no_floor"), 0.f); continue; }
        const float Gap = float(Floor.ImpactPoint.Z - Point.Z);
        if (Floor.ImpactNormal.Z < .65f) { No(Side, TEXT("steep"), Gap); continue; }
        if (FMath::Abs(Gap) > 75.f) { No(Side, TEXT("height"), Gap); continue; }
        if (!bAny && StandsOnPost(Probe, UPalmHotelLobby::Lets(*this), Floor.ImpactPoint, false, [this](const FVector& At, FHitResult& Hit) { return Surface(At, Hit); })) { No(Side, TEXT("post"), Gap); continue; }
        Point.Z = Floor.ImpactPoint.Z + Capsule->GetScaledCapsuleHalfHeight() + 4.f;
        if (!DoorIsClear(Character, Point))
        {
            // Down on the road the edge of a kerb reaches into his capsule. He stands on the kerb there.
            if (!FPalmBoardNewB::StepsOverKerb()) { No(Side, TEXT("blocked"), 0.f); continue; }
            double High = Floor.ImpactPoint.Z;
            for (int32 I = 0; I < 8; ++I)
            {
                const double Round = I * UE_DOUBLE_PI / 4.;
                FHitResult Edge;
                if (Surface(FVector(Floor.ImpactPoint) + FVector(FMath::Cos(Round), FMath::Sin(Round), 0.) * Capsule->GetScaledCapsuleRadius(), Edge) && Edge.ImpactNormal.Z >= .65f && Edge.ImpactPoint.Z - Floor.ImpactPoint.Z < 32.)
                    High = FMath::Max(High, double(Edge.ImpactPoint.Z));
            }
            Point.Z = High + Capsule->GetScaledCapsuleHalfHeight() + 4.f;
            if (!bAny && ModelId == TEXT("Calima") && Rider && Rider->GetSkinnedAsset() && StandingBones.Num() == Rider->GetSkinnedAsset()->GetRefSkeleton().GetNum())
            {
                // A step beside him that neither shoe is on does not carry him either.
                const FReferenceSkeleton& Ref = Rider->GetSkinnedAsset()->GetRefSkeleton();
                const FTransform Stance = StandingOnActor * FTransform(FRotator(0, GetActorRotation().Yaw, 0), Point);
                bool bOn = false;
                for (const bool bLeft : {true, false})
                {
                    const FVector Ankle = Stance.TransformPosition(CalimaTransfer::Held(Ref, StandingBones, bLeft ? TEXT("foot_l") : TEXT("foot_r")).GetLocation());
                    const FVector Ball = Stance.TransformPosition(CalimaTransfer::Held(Ref, StandingBones, bLeft ? TEXT("ball_l") : TEXT("ball_r")).GetLocation());
                    for (const FVector& At : {Ankle, Ball})
                        if (FHitResult Sole; Surface(FVector(At.X, At.Y, Floor.ImpactPoint.Z), Sole)) bOn |= Sole.ImpactPoint.Z > High - 3.;
                }
                if (!bOn) { No(Side, TEXT("post"), float(High - Floor.ImpactPoint.Z)); continue; }
            }
            if (High - Floor.ImpactPoint.Z < 3. || !DoorIsClear(Character, Point)) { No(Side, TEXT("blocked"), float(High - Floor.ImpactPoint.Z)); continue; }
        }
        OutCenter = Point;
        OutSide = Side;
        return true;
    }
    if (!bOut) break;
    }
    return false;
}

FVector APalmVehicle::DriversDoor() const
{
    const FSeat* const Seat = FindSeat(ModelId);
    const float Side = Seat && Seat->Pelvis.Y > 0 ? 1.f : -1.f;
    const float DoorX = !Seat ? 0.f : Seat->bHasStand ? Seat->StandX : Road.bPalmettoPrototype ? 21.f : float(Seat->Pelvis.X) - 12.f;
    return ModelRoot->GetComponentTransform().TransformPosition(FVector(DoorX, Side * Dimensions.Y * .5f, 0.));
}

bool APalmVehicle::BeginCarEntry(ACharacter* Character, APlayerController* PC)
{

    if (GPalmBoardWalk != 0 && !bWalkArrived && StartBoardWalk(Character, PC)) return true;
    if (Driver || IsBoarding() || GetSpeedKmh() > BoardingMaxSpeedKmh || !Character->GetCharacterMovement()->IsMovingOnGround()) return false;
    auto* Source = Appearance(Character);
    if (!Source || !Source->GetSkeletalMeshAsset()) return false;
    UPalmCrashFx::LayNow(*this);
    const FTransform Model = ModelRoot->GetComponentTransform();
    const FVector From = Model.InverseTransformPosition(Character->GetActorLocation());

    bool bFromTop = false;
    if (!SelectDoor(Character, From.Y > 0 ? 1.f : -1.f, ExitCapsule, DoorSide))
    {
        const FSeat* SeatRow = FindSeat(ModelId);
        const float Feet = float(Character->GetActorLocation().Z) - Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
        const float HullTop = float(Hull->GetComponentLocation().Z + Hull->GetScaledBoxExtent().Z);
        if (GPalmExitAlways < 2 || !SeatRow || FMath::Abs(From.X) > Dimensions.X * .5f || FMath::Abs(From.Y) > Dimensions.Y * .5f || Feet < HullTop - 12.f)
        {
            // Neither door will do. Without a word it looks as if the key had not been heard.
            static double Said = -1.;
            if (const double Now = GetWorld()->GetTimeSeconds(); Now < Said || Now - Said > 2.)
            {
                Said = Now;
                UE_LOG(LogTemp, Display, TEXT("PALM_DOOR none car=%s %s"), *ModelId, *StandsHow(ModelRoot->GetComponentTransform(), GetActorTransform(), GroundOffset, RoadWheels));
            }
            // Should it have gone to sleep askew, it wakes and settles: it goes back to sleep by itself.
            SetActorTickEnabled(true);
            return false;
        }
        DoorSide = SeatRow->Pelvis.Y > 0 ? 1.f : -1.f;
        ExitCapsule = Character->GetActorLocation();
        bFromTop = true;
        UE_LOG(LogTemp, Display, TEXT("PALM_ENTERTOP id=%s side=%s feet_above_car_top=%.1f at=%.1f,%.1f,%.1f"), *ModelId, DoorSide < 0.f ? TEXT("L") : TEXT("R"), Feet - HullTop,
            ExitCapsule.X, ExitCapsule.Y, ExitCapsule.Z);
    }

    StandingOnActor = Source->GetComponentTransform().GetRelativeTransform(Character->GetActorTransform());
    BoardingStart = Source->GetComponentTransform().GetRelativeTransform(Model);
    CalimaTransfer::Laid = Model;
    const float Clearance = Dimensions.X * .5f + Character->GetCapsuleComponent()->GetScaledCapsuleRadius() + 12.f;
    FCollisionQueryParams ApproachQuery(SCENE_QUERY_STAT(PalmBoardingApproach), false, this);
    ApproachQuery.AddIgnoredActor(Character);
    ApproachQuery.IgnoreMask = UPalmHotelLobby::Lets(*this);
    const float Radius = Character->GetCapsuleComponent()->GetScaledCapsuleRadius();
    const float Half = Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    const FVector CapsuleOffset = Character->GetActorLocation() - Source->GetComponentLocation();
    FString Stops;
    // The way to the door that is chosen now, round the end of the car he is nearer to, or round the other one.
    const auto Approach = [&](bool bOtherEnd)
    {
        const FRotator ToCabin(0, GetActorRotation().Yaw - DoorSide * 68.f, 0);
        BoardingDoor = (StandingOnActor * FTransform(ToCabin, ExitCapsule)).GetRelativeTransform(Model);
        ApproachPoints.Reset();
        ApproachPoints.Add(BoardingStart.GetLocation());
        const FVector Last = BoardingDoor.GetLocation();
        if (!bFromTop && ((From.Y * DoorSide < -Dimensions.Y * .45f) ||
            (FMath::Abs(From.X) > Clearance && FMath::Abs(From.Y) < FMath::Abs(Last.Y))))
        {
            const double EndX = (From.X >= 0) != bOtherEnd ? Clearance : -Clearance;
            ApproachPoints.Add(FVector(EndX, From.Y, BoardingStart.GetLocation().Z));
            ApproachPoints.Add(FVector(EndX, Last.Y, Last.Z));
        }
        else if (bOtherEnd) return false;
        ApproachPoints.Add(Last);
        ApproachLength = 0.f;
        for (int32 Index = 1; Index < ApproachPoints.Num(); ++Index)
        {
            const FVector A = Model.TransformPosition(ApproachPoints[Index - 1]) + CapsuleOffset;
            const FVector B = Model.TransformPosition(ApproachPoints[Index]) + CapsuleOffset;
            FHitResult Obstacle;
            const auto Blocked = [&](double FromZ, double ToZ)
            {
                return GetWorld()->SweepSingleByChannel(Obstacle, FVector(A.X, A.Y, FromZ + 5.), FVector(B.X, B.Y, ToZ + 5.),
                    FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(Radius * .85f, Half - 4.f), ApproachQuery);
            };
            // The straight line down from a kerb goes through the edge of it. He steps over that: level with the upper end there is nothing in his way.
            const double Upper = FMath::Max(A.Z, B.Z), Steps = FMath::Abs(A.Z - B.Z);
            if (Blocked(A.Z, B.Z) && (!FPalmBoardNewB::StepsOverKerb() || Steps < 3. || Steps > 35. || Blocked(Upper, Upper)))
            {
                if (Stops.IsEmpty()) Stops = GetNameSafe(Obstacle.GetActor());
                return false;
            }
            ApproachLength += FVector::Dist(ApproachPoints[Index - 1], ApproachPoints[Index]);
        }
        // The way is clear for his capsule. The figure itself stands on its shoes there.
        if (FHitResult Floor; ModelId==TEXT("Calima") && Surface(ExitCapsule-FVector(0.,0.,Half),Floor))
        {
            const auto Joint=[Source](const TCHAR* Name) { return Source->GetSocketTransform(Name,RTS_Component).GetLocation(); };
            CalimaTransfer::Raise[0][0]=CalimaTransfer::Raise[0][1]=0.;        // he begins just as he stands
            CalimaTransfer::Settle(BoardingDoor,Model,1,Floor.ImpactPoint.Z,Joint,[this](const FVector& At, FHitResult& Hit) { return Surface(At,Hit); });
            CalimaTransfer::Leaving=false;
            CalimaTransfer::Underfoot(Model,DoorSide,Floor.ImpactPoint.Z,[this](const FVector& At, FHitResult& Hit) { return Surface(At,Hit); });
            ApproachLength -= FVector::Dist(ApproachPoints.Last(1), ApproachPoints.Last());
            ApproachPoints.Last()=BoardingDoor.GetLocation();
            ApproachLength += FVector::Dist(ApproachPoints.Last(1), ApproachPoints.Last());
        }
        return true;
    };
    if (!Approach(false))
    {
        // A sign or a planter by that door is no reason to stand there and press the key in vain.
        if (GPalmBoardOtherWay == 0 || bFromTop) return false;
        bool bWay = Approach(true);
        const float First = DoorSide;
        if (FVector Door; !bWay && SelectDoor(Character, -First, Door, DoorSide) && DoorSide != First)
        {
            ExitCapsule = Door;
            bWay = Approach(false) || Approach(true);
        }
        UE_LOG(LogTemp, Display, TEXT("PALM_BOARDWAY id=%s asked=%s stopped_by=%s door=%s found=%d way_cm=%.0f"), *ModelId, First < 0.f ? TEXT("L") : TEXT("R"), *Stops, DoorSide < 0.f ? TEXT("L") : TEXT("R"), bWay ? 1 : 0,
            ApproachLength);
        if (!bWay) return false;
    }

    SeatRider(Character);
    if (!Rider) return false;
    BoardingSeat = Rider->GetRelativeTransform();
    SeatedBones = Rider->GetBoneSpaceTransforms();
    const auto& Ref = Source->GetSkeletalMeshAsset()->GetRefSkeleton();
    if (SeatedBones.Num() != Ref.GetNum())
    {
        Rider->DestroyComponent();
        Rider = nullptr;
        return false;
    }
    TArray<FTransform> ComponentPose;
    ComponentPose.SetNumUninitialized(Ref.GetNum());
    StandingBones.SetNumUninitialized(Ref.GetNum());
    BoardingLimbs.Init(0, Ref.GetNum());
    const int32 Branches[] = {Ref.FindBoneIndex(TEXT("thigh_l")), Ref.FindBoneIndex(TEXT("thigh_r")),
        Ref.FindBoneIndex(TEXT("clavicle_l")), Ref.FindBoneIndex(TEXT("clavicle_r"))};
    for (int32 Index = 0; Index < Ref.GetNum(); ++Index)
    {
        ComponentPose[Index] = Source->GetSocketTransform(Ref.GetBoneName(Index), RTS_Component);
        const int32 Parent = Ref.GetParentIndex(Index);
        StandingBones[Index] = Parent == INDEX_NONE ? ComponentPose[Index] : ComponentPose[Index].GetRelativeTransform(ComponentPose[Parent]);
        for (int32 Limb = 0; Limb < 4; ++Limb)
            if (Branches[Limb] != INDEX_NONE && (Index == Branches[Limb] || Ref.BoneIsChildOf(Index, Branches[Limb])))
            { BoardingLimbs[Index] = Limb + 1; break; }
    }
    if (HasBoardingLegs())
    {
        for (int32 Leg = 0; Leg < 2; ++Leg)
        {
            const FName Foot = Leg == 0 ? TEXT("foot_l") : TEXT("foot_r");
            const FName Toe = Leg == 0 ? TEXT("ball_l") : TEXT("ball_r");
            StandingFeet[Leg] = Source->GetSocketTransform(Foot, RTS_Component);
            const FVector Ankle = Source->GetSocketLocation(Foot), Ball = Source->GetSocketLocation(Toe);
            SoleHeight[Leg] = FMath::Clamp(float(Ankle.Z - Ball.Z) + 3.f, 7.f, 14.f);
        }
    }
    Driver = Character;
    BoardingController = PC;

    GBoardHold.Car = this;
    GBoardHold.At = Character->GetActorLocation();
    GBoardHold.bEnter = true;
    GBoardHold.bAttached = false;
    bDriverTickWasEnabled = Character->IsActorTickEnabled();
    FPalmBoardNewB::Drawn(*this, *Source);
    GCalimaPace = ModelId==TEXT("Calima") && !bFromTop ? Model.InverseTransformVectorNoScale(Character->GetVelocity()) * FVector(1., 1., 0.) : FVector::ZeroVector;
    Character->GetCharacterMovement()->StopMovementImmediately();
    Character->GetCharacterMovement()->DisableMovement();
    Character->DisableInput(PC);
    Character->SetActorTickEnabled(false);
    Character->SetActorEnableCollision(false);
    Character->SetActorHiddenInGame(true);
    if (bPatrolUnit)
        if (auto* Hero = Cast<AGulfCharacter>(Character)) Hero->ReportCrime(25.f);
    bPatrolUnit = bResponding = bDeserted = false;
    Route.Reset();
    Speed = VerticalSpeed = Throttle = Steering = 0.f;
    bBrake = bDescend = false;
    Road.ResetMotion();
    const float ApproachSeconds = (!PackRow && LowCockpit(ModelId)) ? FMath::Max(.52f, ApproachLength / 156.f) : HasBoardingLegs() ? FMath::Max(.57f, ApproachLength / 158.f) : FMath::Max(.22f, ApproachLength / 235.f);
    float TransferSeconds = !PackRow && LowCockpit(ModelId) ? 1.68f : 1.04f;
    if (ModelId==TEXT("Calima")) TransferSeconds=2.52f;
    if (ActorHasTag(TEXT("PalmEV"))) TransferSeconds=PalmEVTransfer::Seconds(DoorSide,ModelId);
    if (HasBoardingLegs())
    {
        PlanFootsteps();
        const float Across = FMath::Abs(BoardingSeat.GetLocation().Y - BoardingDoor.GetLocation().Y);
        TransferSeconds = 1.2f + FMath::Clamp((Across - 100.f) / 260.f, 0.f, .46f);
    }
    BoardingDuration = ApproachSeconds + TransferSeconds;
    ApproachFraction = ApproachSeconds / BoardingDuration;
    BoardingPhase = EBoardingPhase::Enter;
    BoardingTime = bFromTop ? BoardingDuration : 0.f;
    bPlayedDoorOpen = bFromTop;
    SetActorTickInterval(0.f);
    SetActorTickEnabled(true);

    GPalmBoardViewCar = (!bFromTop && FPalmBoardNewB::Takes(*this, Character, DoorSide)) ? this : nullptr;
    ViewYaw = bFromTop ? 0.f : -DoorSide * PalmBoardViewDeg(this);

    ViewPitch = -10.f;
    Boom->SetRelativeRotation(FRotator(ViewPitch, ViewYaw, 0));
    PC->SetViewTargetWithBlend(this, .24f);
    PoseBoarding(0.f);
    return true;
}

bool APalmVehicle::IsBoardWalkEnabled() { return GPalmBoardWalk != 0; }

// The panel leaves its seal by swinging its rear edge 13 cm out within the first
// 4 % of its way (PalmCalimaLift::Swing). At an even pace that is one picture.
// It goes the same way, more slowly at first, and is back on time by a third.
static float LiftPace(float Opening)
{
    constexpr float Loose = .14f, Level = .335f, Swung = .043f;
    if (Opening >= Level) return Opening;
    return Opening < Loose ? Opening * (Swung / Loose) : Swung + (Opening - Loose) * ((Level - Swung) / (Level - Loose));
}

float APalmVehicle::BoardingDoorFraction(float IntoSeat) const
{
    float Today = DoorAngleFraction(IntoSeat, ApproachFraction);
    if (!PackRow && LowCockpit(ModelId))
    {
        const float Phase = (IntoSeat - ApproachFraction) / (1.f - ApproachFraction);
        const float Start = (ModelId==TEXT("Meteora") || ActorHasTag(TEXT("PalmEV"))) ? .86f : .56f;
        Today = Ramp(IntoSeat, ApproachFraction * Start, ApproachFraction + (1.f - ApproachFraction) * .16f)
            * (1.f - Ramp(Phase, .77f, 1.f));
    }
    if (ModelId==TEXT("Calima"))
    {
        // The lift controls its own acceleration. Get clear of the door
        // before the first foot crosses the sill, in either direction.
        const float Phase=(IntoSeat-ApproachFraction)/(1.f-ApproachFraction);
        return LiftPace(FMath::Clamp((Phase+.14f)/.405f,0.f,1.f)*FMath::Clamp((1.f-Phase)/.31f,0.f,1.f));
    }
    if (DoorPreOpen <= 0.f || BoardingPhase != EBoardingPhase::Enter) return Today;
    const float SeatPhase = FMath::Clamp((IntoSeat - ApproachFraction) / (1.f - ApproachFraction), 0.f, 1.f);
    return FMath::Max(Today, DoorPreOpen * (1.f - Ramp(SeatPhase, .69f, 1.f)));
}

float APalmVehicle::LeafReach(float Side) const
{
    const auto* Leaf = Side < 0.f ? LeftDoor.Get() : RightDoor.Get();
    const UStaticMesh* Mesh = Leaf ? Leaf->GetStaticMesh() : nullptr;
    if (!Mesh) return 0.f;
    const FBox Box = Mesh->GetBoundingBox();
    const float Link = !PackRow && ModelId==TEXT("Meteora") ? 7.f : 0.f;
    return Link + float(FVector2D(FMath::Max(FMath::Abs(Box.Min.X), FMath::Abs(Box.Max.X)), FMath::Max(FMath::Abs(Box.Min.Y), FMath::Abs(Box.Max.Y))).Size());
}

float APalmVehicle::LeafGap(const FVector& WorldPoint, float Side, float Radius) const
{
    const auto* Leaf = Side < 0.f ? LeftDoor.Get() : RightDoor.Get();
    const float Reach = LeafReach(Side);
    if (!Leaf || Reach <= 0.f) return 9999.f;
    const FVector2D Point(ModelRoot->GetComponentTransform().InverseTransformPosition(WorldPoint));
    const FVector2D Hinge(Leaf->GetRelativeLocation());
    const float Yaw = FMath::DegreesToRadians(Leaf->GetRelativeRotation().Yaw);
    const FVector2D Along(FMath::Cos(Yaw), FMath::Sin(Yaw));
    const float T = FMath::Clamp(float(FVector2D::DotProduct(Point - Hinge, Along)), 0.f, Reach);
    return float(FVector2D::Distance(Point, Hinge + Along * T)) - Radius;
}

bool APalmVehicle::StartBoardWalk(ACharacter* Character, APlayerController* PC)
{
    auto* Hero = Cast<AGulfCharacter>(Character);
    if (!Hero || !PC || Walker.IsValid()) return false;
    if (Driver || IsBoarding() || GetSpeedKmh() > BoardingMaxSpeedKmh || !Character->GetCharacterMovement()->IsMovingOnGround()) return false;
    const auto* Source = Appearance(Character);
    if (!Source || !Source->GetSkeletalMeshAsset()) return false;

    if (Source->GetSkeletalMeshAsset()->GetPathName().Contains(TEXT("/Female/"))) return false;

    const FPalmMotionPlan& Plan = UPalmMotionLibrary::ActivePlan();
    if (Plan.Name == TEXT("BSet") || Plan.Name == TEXT("A") || Plan.Name == TEXT("B")) return false;

    if (GPalmBoardWalkAim == 0 && Hero->IsAimHeld()) return false;
    const FTransform Model = ModelRoot->GetComponentTransform();
    const FVector From = Model.InverseTransformPosition(Character->GetActorLocation());

    const float Pace = Character->GetVelocity().Size2D();
    {
        const float OffX = FMath::Max(0.f, float(FMath::Abs(From.X) - Dimensions.X * .5)), OffY = FMath::Max(0.f, float(FMath::Abs(From.Y) - Dimensions.Y * .5));
        if (Pace >= Plan.SprintFrom && FMath::Sqrt(OffX * OffX + OffY * OffY) < GPalmBoardWalkRunNear) return false;
    }
    FVector DoorWorld;
    float Side = -1.f;
    const float StandsOn = From.Y > 0 ? 1.f : -1.f;
    if (!SelectDoor(Character, StandsOn, DoorWorld, Side)) return false;

    if (Side != StandsOn) return false;
    const auto* Capsule = Character->GetCapsuleComponent();
    const float Radius = Capsule->GetScaledCapsuleRadius(), Half = Capsule->GetScaledCapsuleHalfHeight();
    const FVector2D Door(Model.InverseTransformPosition(DoorWorld));
    const FVector2D Here(From);

    const auto Standable = [&](const FVector2D& At, FVector& OutWorld)
    {
        OutWorld = Model.TransformPosition(FVector(At.X, At.Y, 0));
        FHitResult Floor;
        if (!Surface(OutWorld, Floor) || Floor.ImpactNormal.Z < .65f || FMath::Abs(Floor.ImpactPoint.Z - OutWorld.Z) > 75.f) return false;
        OutWorld.Z = Floor.ImpactPoint.Z + Half + 4.f;
        return DoorIsClear(Character, OutWorld);
    };
    FVector2D Stand = Door;
    bool bLeafClear = false;
    // A person approaching the step does not need to circle the arc of
    // a conventional door. The powered lift waits until the approach ends.
    const float Reach = ModelId==TEXT("Calima") ? 0.f : LeafReach(Side);
    FVector2D Hinge = FVector2D::ZeroVector;
    if (Reach > 0.f)
    {
        Hinge = FVector2D((Side < 0.f ? LeftDoor : RightDoor)->GetRelativeLocation());
        const FVector2D Out = Door - Hinge;
        const float Need = Reach + Radius + WalkLeafMargin;
        FVector Unused;
        if (Out.Size() >= Need) bLeafClear = true;
        else if (Standable(Hinge + Out.GetSafeNormal() * Need, Unused))
        {
            Stand = Hinge + Out.GetSafeNormal() * Need;
            bLeafClear = true;
        }
    }

    if (Reach > 0.f && !bLeafClear) return false;

    if (FVector2D::Distance(Here, Stand) <= WalkShortStep || FVector2D::Distance(Here, Door) <= WalkNearDoor) return false;

    if (Pace >= Plan.JogFrom && FVector2D::Distance(Here, Stand) < GPalmBoardWalkJogNear) return false;

    const FVector FaceWorld = FRotator(0, GetActorRotation().Yaw - Side * 68.f, 0).Vector();
    const FVector2D Face = FVector2D(Model.InverseTransformVectorNoScale(FaceWorld)).GetSafeNormal();
    const FVector2D Pre = Stand - Face * WalkPreLength;
    FVector Unused;
    const bool bDirect = FVector2D::Distance(Here, Stand) < WalkPreLength + 30.f ||
        FVector2D::DotProduct((Stand - Here).GetSafeNormal(), Face) > .82f || !Standable(Pre, Unused);

    if (GPalmBoardWalkFree > 0.f)
    {
        const FVector2D Keep(Dimensions.X * .5f + Radius + WalkBodyMargin, Dimensions.Y * .5f + Radius + WalkBodyMargin);
        TArray<FVector2D, TInlineAllocator<8>> Way;
        FVector2D At = Here;
        Way.Add(At);
        if (FMath::Abs(At.X) < Keep.X && FMath::Abs(At.Y) < Keep.Y)
        {
            if (Keep.X - FMath::Abs(At.X) < Keep.Y - FMath::Abs(At.Y)) At = FVector2D((At.X < 0. ? -1. : 1.) * (Keep.X + 30.), At.Y);
            else At = FVector2D(At.X, (At.Y < 0. ? -1. : 1.) * (Keep.Y + 30.));
            Way.Add(At);
        }
        const FVector2D Goal = bDirect ? Stand : Pre;
        if (CrossesBody(At, Goal, Keep))
        {
            const FVector2D Corner(Keep.X + 14.f, Keep.Y + 14.f);
            const FVector2D Corners[4] = {{Corner.X, Corner.Y}, {Corner.X, -Corner.Y}, {-Corner.X, -Corner.Y}, {-Corner.X, Corner.Y}};
            double Best = 1.e9;
            int32 First = INDEX_NONE, Second = INDEX_NONE;
            for (int32 A = 0; A < 4; ++A)
            {
                if (CrossesBody(At, Corners[A], Keep)) continue;
                if (!CrossesBody(Corners[A], Goal, Keep))
                {
                    const double Length = FVector2D::Distance(At, Corners[A]) + FVector2D::Distance(Corners[A], Goal);
                    if (Length < Best) { Best = Length; First = A; Second = INDEX_NONE; }
                }
                for (const int32 B : {(A + 1) % 4, (A + 3) % 4})
                {
                    if (CrossesBody(Corners[B], Goal, Keep)) continue;
                    const double Length = FVector2D::Distance(At, Corners[A]) + FVector2D::Distance(Corners[A], Corners[B]) + FVector2D::Distance(Corners[B], Goal);
                    if (Length < Best) { Best = Length; First = A; Second = B; }
                }
            }
            if (First != INDEX_NONE) Way.Add(Corners[First]);
            if (Second != INDEX_NONE) Way.Add(Corners[Second]);
        }
        Way.Add(Goal);
        if (!bDirect) Way.Add(Stand);
        FCollisionQueryParams WayQuery(SCENE_QUERY_STAT(PalmBoardWalkWay), false, this);
        WayQuery.AddIgnoredActor(Character);
        const float TestHalf = FMath::Max(Radius * .85f, Half - GPalmBoardWalkFree * .5f);
        const float TestZ = float(Character->GetActorLocation().Z) - Half + GPalmBoardWalkFree + TestHalf;
        for (int32 Index = 1; Index < Way.Num(); ++Index)
        {
            FVector A = Model.TransformPosition(FVector(Way[Index - 1].X, Way[Index - 1].Y, 0));
            FVector B = Model.TransformPosition(FVector(Way[Index].X, Way[Index].Y, 0));
            A.Z = B.Z = TestZ;
            FHitResult Obstacle;
            if (GetWorld()->SweepSingleByChannel(Obstacle, A, B, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(Radius * .85f, TestHalf), WayQuery))
            {
                if (GPalmBoardWalkTrace != 0)
                    UE_LOG(LogTemp, Display, TEXT("PALM_BW NOWAY id=%s side=%.0f from=%.1f,%.1f leg=%d of %d to=%.1f,%.1f hit=%s free=%.0f"), *ModelId, Side, Here.X, Here.Y,
                        Index, Way.Num() - 1, Way[Index].X, Way[Index].Y, Obstacle.GetActor() ? *Obstacle.GetActor()->GetName() : TEXT("-"), GPalmBoardWalkFree);
                return false;
            }
        }
    }

    Walker = Character;
    WalkController = PC;
    WalkStand = Stand;
    WalkPre = Pre;
    WalkDoorPoint = Door;
    WalkSide = Side;
    WalkHinge = Hinge;
    WalkReach = Reach;

    bWalkKeepPace = Character->GetVelocity().Size2D() > 160.f && FVector2D::Distance(Here, Stand) <= WalkJogFrom;
    WalkTime = WalkStill = WalkStall = WalkDoorTime = WalkAtRest = WalkPause = 0.f;
    WalkNudges = 0;
    WalkStage = bDirect ? 1 : 0;
    WalkTries = 0;
    bWalkLeafClear = bLeafClear && ModelId!=TEXT("Calima");
    bWalkJog = false;
    bWalkTraced = false;
    DoorPreOpen = 0.f;
    WalkMinBody = WalkMinHull = WalkMinLeaf = 1.e6f;
    WalkArrivedAt = WalkStandError = WalkYawError = 0.f;
    UE_LOG(LogTemp, Display, TEXT("PALM_BW START id=%s side=%.0f from=%.1f,%.1f yaw=%.1f speed=%.1f door=%.1f,%.1f stand=%.1f,%.1f pre=%.1f,%.1f direct=%d hinge=%.1f,%.1f reach=%.1f leafclear=%d dims=%.1f,%.1f radius=%.1f"),
        *ModelId, Side, Here.X, Here.Y, FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw, Character->GetActorRotation().Yaw), Character->GetVelocity().Size2D(),
        Door.X, Door.Y, Stand.X, Stand.Y, Pre.X, Pre.Y, bDirect ? 1 : 0, Hinge.X, Hinge.Y, Reach, bLeafClear ? 1 : 0, Dimensions.X, Dimensions.Y, Radius);
    Hero->BeginBoardWalk(this);
    return true;
}

void APalmVehicle::AbandonBoardWalk(ACharacter* Character, const TCHAR* Why)
{
    if (!Walker.IsValid() || Walker.Get() != Character) return;
    UE_LOG(LogTemp, Display, TEXT("PALM_BW END id=%s result=%s t=%.3f stage=%d min_body=%.1f min_hull=%.1f min_leaf=%.1f"), *ModelId, Why, WalkTime, WalkStage,
        WalkMinBody, WalkMinHull, WalkMinLeaf);
    if (DoorPreOpen > 0.f) SetDoorOpening(WalkSide, 0.f);
    DoorPreOpen = 0.f;
    Walker.Reset();
    WalkController.Reset();
}

APalmVehicle::EBoardWalk APalmVehicle::StepBoardWalk(ACharacter* Character, bool bStopEnded, float Dt, FVector& OutDirection, bool& bOutJog)
{
    OutDirection = FVector::ZeroVector;
    bOutJog = false;
    if (!Walker.IsValid() || Walker.Get() != Character) return EBoardWalk::Failed;
    const auto Fail = [&](const TCHAR* Why) { AbandonBoardWalk(Character, Why); return EBoardWalk::Failed; };
    if (GPalmBoardWalk == 0) return Fail(TEXT("switched-off"));
    if (Driver || IsBoarding() || GetSpeedKmh() > BoardingMaxSpeedKmh) return Fail(TEXT("car-left"));
    if (!Character->GetCharacterMovement()->IsMovingOnGround()) return Fail(TEXT("off-ground"));
    WalkTime += Dt;

    if ((WalkStage < 2 && WalkTime > WalkSeconds) || (WalkStage == 2 && WalkTime > WalkSeconds + WalkStopSeconds)) return Fail(TEXT("timeout"));
    const FTransform Model = ModelRoot->GetComponentTransform();
    const FVector2D Here(Model.InverseTransformPosition(Character->GetActorLocation()));
    if (Here.Size() > 1600.f) return Fail(TEXT("far"));
    const float Radius = Character->GetCapsuleComponent()->GetScaledCapsuleRadius();
    const float Going = Character->GetVelocity().Size2D();
    const float Left = FVector2D::Distance(Here, WalkStand);

    {
        const auto Outside = [&](const FVector2D& Half)
        {
            const FVector2D D(FMath::Abs(Here.X) - Half.X, FMath::Abs(Here.Y) - Half.Y);
            return float(D.X > 0. && D.Y > 0. ? D.Size() : FMath::Max(D.X, D.Y)) - Radius;
        };
        const float ToBody = Outside(FVector2D(Dimensions.X * .5f, Dimensions.Y * .5f));
        const FVector Extent = Hull->GetUnscaledBoxExtent();
        const float ToHull = Outside(FVector2D(Extent.X, Extent.Y));
        const float Leaf = LeafGap(Character->GetActorLocation(), WalkSide, Radius);
        if (ToBody < WalkMinBody) { WalkMinBody = ToBody; WalkMinBodyAt = Here; }
        WalkMinHull = FMath::Min(WalkMinHull, ToHull);
        WalkMinLeaf = FMath::Min(WalkMinLeaf, Leaf);
        if (GPalmBoardWalkTrace != 0)
        {
            const auto* Source = Appearance(Character);
            const FVector L = Source->GetSocketLocation(TEXT("foot_l")), R = Source->GetSocketLocation(TEXT("foot_r"));
            const FVector LB = Source->GetSocketLocation(TEXT("ball_l")), RB = Source->GetSocketLocation(TEXT("ball_r"));
            const FVector W = Character->GetActorLocation();
            UE_LOG(LogTemp, Display, TEXT("PALM_BW STEP id=%s t=%.3f stage=%d at=%.1f,%.1f world=%.2f,%.2f,%.2f yaw=%.1f speed=%.1f left=%.1f ended=%d door=%.1f body=%.1f hull=%.1f leaf=%.1f foot_l=%.2f,%.2f,%.2f foot_r=%.2f,%.2f,%.2f ball_l=%.2f,%.2f,%.2f ball_r=%.2f,%.2f,%.2f"),
                *ModelId, WalkTime, WalkStage, Here.X, Here.Y, W.X, W.Y, W.Z, FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw, Character->GetActorRotation().Yaw), Going, Left,
                bStopEnded ? 1 : 0, DoorPreOpen * 66.f, ToBody, ToHull, Leaf, L.X, L.Y, L.Z, R.X, R.Y, R.Z, LB.X, LB.Y, LB.Z, RB.X, RB.Y, RB.Z);
        }
    }

    if (WalkStage == 3)
    {
        // A blast has thrown the car up while he came: he waits by the door until it is down, or he would be drawn along with it.
        if (UPalmCrashFx::InAir(*this)) return WalkTime - WalkArrivedAt > 5.f ? Fail(TEXT("in-the-air")) : EBoardWalk::Walk;

        if (FPalmBoardNewB::OwnsDoor(*this, Character)) bWalkLeafClear = false;

        if (bWalkLeafClear && LeafReach(WalkSide) > 0.f && GPalmBoardWalkDoor > 0.f)
        {
            if (WalkDoorTime <= 0.f) PlayCue(TEXT("car_door_open"), .65f);
            WalkDoorTime += Dt;
            DoorPreOpen = FMath::Max(.001f, Ramp(WalkDoorTime, 0.f, GPalmBoardWalkDoor));
            SetDoorOpening(WalkSide, DoorPreOpen);
            if (WalkDoorTime < GPalmBoardWalkDoor - 1.e-4f) return EBoardWalk::Walk;
        }
        bWalkArrived = true;
        const bool bBegan = BeginCarEntry(Character, WalkController.Get());
        bWalkArrived = false;
        if (!bBegan) return Fail(TEXT("refused-at-door"));
        if (DoorSide != WalkSide && DoorPreOpen > 0.f)
        {
            SetDoorOpening(WalkSide, 0.f);
            DoorPreOpen = 0.f;
        }
        if (DoorPreOpen > 0.f) bPlayedDoorOpen = true;
        UE_LOG(LogTemp, Display, TEXT("PALM_BW END id=%s result=boarded side=%.0f t=%.3f arrived=%.3f stand_error=%.1f yaw_error=%.1f tries=%d preopen=%.2f approach=%.1f sequence=%.3f min_body=%.1f at=%.1f,%.1f min_hull=%.1f min_leaf=%.1f"),
            *ModelId, WalkSide, WalkTime, WalkArrivedAt, WalkStandError, WalkYawError, WalkTries, DoorPreOpen, ApproachLength, BoardingDuration,
            WalkMinBody, WalkMinBodyAt.X, WalkMinBodyAt.Y, WalkMinHull, WalkMinLeaf);
        Walker.Reset();
        WalkController.Reset();
        return EBoardWalk::Boarded;
    }

    if (WalkStage == 2)
    {

        if (Going < 3.f && bStopEnded) WalkStill += Dt; else WalkStill = 0.f;
        if (Going < 3.f) WalkAtRest += Dt; else WalkAtRest = 0.f;
        if (WalkStill < .06f && WalkAtRest < .4f) return EBoardWalk::Walk;
        WalkAtRest = 0.f;

        const bool bClearNow = !bWalkLeafClear || WalkReach <= 0.f || FVector2D::Distance(Here, WalkHinge) >= WalkReach + Radius + 2.f;
        bWalkLeafClear = bWalkLeafClear && bClearNow;
        WalkStage = 3;
        WalkArrivedAt = WalkTime;
        WalkStandError = Left;
        WalkYawError = FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw - WalkSide * 68.f, Character->GetActorRotation().Yaw);
        return EBoardWalk::Walk;
    }

    const FVector2D Final = (WalkStand - WalkPre).GetSafeNormal();
    const float ToPre = float(FVector2D::Distance(Here, WalkPre));
    if (WalkStage == 0 && (ToPre < 12.f || (ToPre < WalkLookAhead && FVector2D::DotProduct(Here - WalkPre, Final) >= 0.) || Left < WalkPreLength * .6f)) WalkStage = 1;
    const FVector2D Goal = WalkStage == 0 ? WalkPre : WalkStand;
    FVector2D Next = Goal;

    if (WalkStage == 0 && ToPre < WalkLookAhead) Next = WalkPre + Final * FMath::Min(WalkLookAhead - ToPre, WalkPreLength);
    float Way = float(FVector2D::Distance(Here, Goal)) + (WalkStage == 0 ? WalkPreLength : 0.f);
    const FVector2D Keep(Dimensions.X * .5f + Radius + WalkBodyMargin, Dimensions.Y * .5f + Radius + WalkBodyMargin);
    bool bRound = false;
    if (FMath::Abs(Here.X) < Keep.X && FMath::Abs(Here.Y) < Keep.Y)
    {

        bRound = true;
        if (Keep.X - FMath::Abs(Here.X) < Keep.Y - FMath::Abs(Here.Y)) Next = FVector2D(FMath::Sign(Here.X) * (Keep.X + 30.f), Here.Y);
        else Next = FVector2D(Here.X, FMath::Sign(Here.Y) * (Keep.Y + 30.f));
    }
    else if (CrossesBody(Here, Goal, Keep))
    {
        bRound = true;
        const FVector2D Corner(Keep.X + 14.f, Keep.Y + 14.f);
        const FVector2D Corners[4] = {{Corner.X, Corner.Y}, {Corner.X, -Corner.Y}, {-Corner.X, -Corner.Y}, {-Corner.X, Corner.Y}};
        double Best = 1.e9;
        for (int32 A = 0; A < 4; ++A)
        {
            if (CrossesBody(Here, Corners[A], Keep)) continue;
            if (!CrossesBody(Corners[A], Goal, Keep))
            {
                const double Length = FVector2D::Distance(Here, Corners[A]) + FVector2D::Distance(Corners[A], Goal);
                if (Length < Best) { Best = Length; Next = Corners[A]; }
            }
            for (const int32 B : {(A + 1) % 4, (A + 3) % 4})
            {
                if (CrossesBody(Corners[B], Goal, Keep)) continue;
                const double Length = FVector2D::Distance(Here, Corners[A]) + FVector2D::Distance(Corners[A], Corners[B]) + FVector2D::Distance(Corners[B], Goal);
                if (Length < Best) { Best = Length; Next = Corners[A]; }
            }
        }
        if (Best < 1.e8) Way = float(Best) + (WalkStage == 0 ? WalkPreLength : 0.f);
    }

    const float StopLead = FMath::Max(0.f, GPalmBoardWalkStop + (FMath::Min(Dt, .2f) - WalkTunedTick) * .5f);
    if (WalkStage == 1 && !bRound && Left <= FMath::Max(3.f, Going * StopLead))
    {
        WalkStage = 2;
        WalkStill = WalkAtRest = 0.f;
        return EBoardWalk::Walk;
    }

    if (WalkPause > 0.f)
    {
        WalkPause -= Dt;
        return EBoardWalk::Walk;
    }
    if (Going < 12.f && WalkTime > .8f) WalkStall += Dt; else WalkStall = 0.f;
    if (WalkStall > .8f)
    {
        if (++WalkNudges > 2) return Fail(TEXT("blocked"));
        WalkStall = 0.f;
        WalkPause = .1f;
        return EBoardWalk::Walk;
    }
    if (Way > WalkJogFrom) bWalkJog = true;
    else if (Way < WalkJogUntil) bWalkJog = false;
    bOutJog = bWalkJog || bWalkKeepPace;
    const FVector2D Aim = (Next - Here).GetSafeNormal();
    OutDirection = Model.TransformVectorNoScale(FVector(Aim.X, Aim.Y, 0)).GetSafeNormal2D();
    return EBoardWalk::Walk;
}

bool APalmVehicle::BeginCarExit(APlayerController* PC)
{
    if (GetSpeedKmh() > BoardingMaxSpeedKmh || !Rider || !Driver || IsBoarding()) return false;
    UPalmCrashFx::LayNow(*this);
    const FSeat* Seat = FindSeat(ModelId);

    if (!Seat) return false;
    FExitAlwaysState Plan;
    float PlaceFromDoor = 0.f;
    const bool bLift = ModelId==TEXT("Calima"), bOwnFeet = !GExitForced;
    const uint8 Lets = UPalmHotelLobby::Lets(*this);
    const float OwnSide = Seat->Pelvis.Y > 0 ? 1.f : -1.f;
    const FVector HadPlace = ExitCapsule;
    const float HadSide = DoorSide;
    FExitProbe Probe;
    {
        const auto* Capsule = Driver->GetCapsuleComponent();
        Probe.World = GetWorld();
        Probe.Car = this;
        Probe.Hero = Driver;
        Probe.Model = ModelRoot->GetComponentTransform();
        Probe.Body = FVector2D(Dimensions.X * .5, Dimensions.Y * .5);
        Probe.Hull = FVector2D(GetHullExtentOld().X, GetHullExtentOld().Y);
        Probe.Own = Hull->GetComponentTransform();
        Probe.Box = Hull->GetScaledBoxExtent();
        Probe.Radius = Capsule->GetScaledCapsuleRadius();
        Probe.Half = Capsule->GetScaledCapsuleHalfHeight();
        Probe.TopZ = float(Hull->GetComponentLocation().Z + Hull->GetScaledBoxExtent().Z);
        Probe.RoofZ = FMath::Max(Probe.TopZ, Probe.TopZ + 19.f + float(Dimensions.Z) - 2.f * GroundOffset - 3.f);
        Probe.RoofX = float(Seat->Pelvis.X) - 20.f;
    }
    if (const double Now = GetWorld()->GetTimeSeconds(); bOwnFeet && GExitAsks.Get() == this && Now < GExitAsksUntil && GExitAskAt.Num() > 0 && Now >= GExitLooked && Now < GExitLooked + .2 && Throttle <= .1f)
    {
        for (const FVector& At : GExitAskAt) AskWalkersAside(Probe, At, GExitAskSteps);
        WantsOutUntil = Now + .5;
        return false;
    }
    // Ground broad enough for both his feet: nobody gets out onto the top of a post.
    // The same place is looked at again and again with one key, and the ground does not change meanwhile.
    struct FGroundKnown { FVector At; double Wide; bool bHolds; FHitResult Hit; };
    TArray<FGroundKnown> Grounds;
    const auto Looks = [this, bOwnFeet](const FVector& At, FHitResult& Hit, double Wide, int32 Least)
    {
        if (!Surface(At, Hit)) return false;
        if (!bOwnFeet || Hit.ImpactNormal.Z < .65f) return true;
        int32 Same = 0;
        for (int32 I = 0; I < 8 && Same < Least && Same + 8 - I >= Least; ++I)
        {
            const double Round = I * UE_DOUBLE_PI / 4., X = Wide * FMath::Cos(Round), Y = Wide * FMath::Sin(Round);
            const double Level = Hit.ImpactPoint.Z - (Hit.ImpactNormal.X * X + Hit.ImpactNormal.Y * Y) / Hit.ImpactNormal.Z;
            FHitResult Near;
            if (Surface(FVector(Hit.ImpactPoint.X + X, Hit.ImpactPoint.Y + Y, At.Z), Near) && FMath::Abs(Near.ImpactPoint.Z - Level) < 12.) ++Same;
        }
        return Same >= Least;
    };
    const auto Holds = [&Looks, &Grounds](const FVector& At, FHitResult& Hit, double Wide, int32 Least)
    {
        for (const FGroundKnown& One : Grounds)
            if (One.Wide == Wide && One.At == At) { Hit = One.Hit; return One.bHolds; }
        const bool bHolds = Looks(At, Hit, Wide, Least);
        Grounds.Add({At, Wide, bHolds, Hit});
        return bHolds;
    };
    const auto GroundAt = [&Holds](const FVector& At, FHitResult& Hit) { return Holds(At, Hit, 24., 4); };
    const auto ShoeAt = [&Holds](const FVector& At, FHitResult& Hit) { return Holds(At, Hit, 20., 3); };       // half a shoe on the edge of a pavement will do
    int32 Down = 0;
    for (const FRoadWheel& Wheel : RoadWheels) Down += Wheel.SupportNormal.Z > .58f;
    const bool bHangs = Kind == EPalmVehicleKind::Car && RoadWheels.Num() >= 4 && Down < 3;         // it lies on another car or hangs over an edge
    if (bHangs && bOwnFeet && Down == 0 && VerticalSpeed < -60.f)
    {
        // Still on its way down. It lands first, and then he gets out by himself.
        const double Now = GetWorld()->GetTimeSeconds();
        if (GExitAsks.Get() != this || Now > GExitAsksUntil + .5) { GExitAsks = this; GExitAsksUntil = Now + ExitWaits; GExitAskSteps.Reset(); GExitAskAt.Reset(); }
        if (Now < GExitAsksUntil && Throttle <= .1f) WantsOutUntil = Now + .5;
        return false;
    }
    // What the look for a way costs, in one line.
    struct FExitCost
    {
        double From = FPlatformTime::Seconds();
        int32 Ways = 0, Poses = 0, Rough = 0, Fine = 0;
        const FString& Id;
        explicit FExitCost(const FString& InId) : Id(InId) {}
        void Say()
        {
            if (From < 0.) return;
            UE_LOG(LogTemp, Display, TEXT("PALM_EXIT_COST id=%s ms=%.2f ways=%d poses=%d boxes=%d sweeps=%d"), *Id, (FPlatformTime::Seconds() - From) * 1000., Ways, Poses, Rough, Fine);
            From = -1.;
        }
        ~FExitCost() { Say(); }
    } Cost(ModelId);
    GLiftKnown = FLiftKnown();
    const TGuardValue<bool> Known(GLiftKnown.bOn, true);
    const FExitAlwaysState HadExit = GExit;
    const FBoardHold HadHold = GBoardHold;
    const FTransform HadDoor = BoardingDoor, HadStart = BoardingStart;
    const TArray<FVector> HadPoints = ApproachPoints;
    const float HadLength = ApproachLength, HadSeconds = BoardingDuration, HadFraction = ApproachFraction;
    GExit = FExitAlwaysState();

    GBoardHold.Car = this;
    GBoardHold.bEnter = false;
    GBoardHold.bAttached = Driver->GetAttachParentActor() == this && Driver->GetRootComponent() != nullptr;
    GBoardHold.At = GBoardHold.bAttached ? Driver->GetRootComponent()->GetRelativeLocation() : FVector::ZeroVector;

    FPalmBoardNewB::Stands(*this);
    const FTransform Model = ModelRoot->GetComponentTransform();
    const float Yaw = GetActorRotation().Yaw;
    const auto LayOut = [&]
    {
        const FVector DoorAt = GExit.bFarPlace ? GExit.DoorPoint : ExitCapsule;
        // Out of the coupe to a place of his own beside the door: he faces the road all the way. Elsewhere he turns as before.
        CalimaTransfer::Leaving = ModelId==TEXT("Calima") && GExit.Where==0 && !GExit.bFarPlace && CalimaTransfer::GPalmCalimaClose>1;
        BoardingDoor = (StandingOnActor * FTransform(FRotator(0, CalimaTransfer::Leaving ? Yaw : Yaw - DoorSide * 68.f, 0), DoorAt)).GetRelativeTransform(Model);
        BoardingStart = (StandingOnActor * FTransform(FRotator(0, Yaw, 0), DoorAt)).GetRelativeTransform(Model);
        CalimaTransfer::Laid = Model;
        // Out of a car that hangs he gets as far as he would on the road, and only then, clear of what is under it, down to the ground.
        const FVector Beside = Model.InverseTransformPosition(DoorAt - FVector(0., 0., Probe.Half + 4.));
        const double Falls = bHangs || (bOwnFeet && ModelId==TEXT("Calima") && GExit.Where==0 && !GExit.bFarPlace) ? Model.TransformPosition(FVector(Beside.X, Beside.Y, 0.)).Z - (DoorAt.Z - Probe.Half - 4.) : 0.;
        if (FHitResult Floor; ModelId==TEXT("Calima") && Rider && Rider->GetSkinnedAsset() &&
            Surface(DoorAt-FVector(0.,0.,Driver->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()),Floor))
        {
            const FReferenceSkeleton& Ref=Rider->GetSkinnedAsset()->GetRefSkeleton();
            const auto Joint=[&](const TCHAR* Name) { return CalimaTransfer::Held(Ref,StandingBones,Name).GetLocation(); };
            CalimaTransfer::Underfoot(Model,DoorSide,Floor.ImpactPoint.Z,ShoeAt);
            for (int Spot=0; Spot<2; ++Spot)
            {
                FTransform& Stance=Spot ? BoardingDoor : BoardingStart;
                CalimaTransfer::Raise[Spot][0]=CalimaTransfer::Raise[Spot][1]=0.;
                if (GExit.Where==0 && !GExit.bFarPlace)
                    CalimaTransfer::Settle(Stance,Model,Spot,Floor.ImpactPoint.Z,Joint,ShoeAt);
                else CalimaTransfer::Stand(Stance,Model,Floor.ImpactPoint.Z,CalimaTransfer::LowShoe(Ref,StandingBones),GExit.bFarPlace ? 60. : 12.);     // a far landing has a height of its own
            }
        }
        if (Falls > 25.)
        {
            BoardingDoor.AddToTranslation(Model.InverseTransformVectorNoScale(FVector(0., 0., Falls)));
            // The takeoff is nearer the seat than the landing. His feet
            // cross the sill before he moves back outside the swing arc.
            if (bHangs && PackRow)
            {
                const FVector Launch = BoardingDoor.GetLocation();
                BoardingDoor.AddToTranslation(FVector(FMath::Clamp(-60. - Launch.X, 0., 43.),
                    -DoorSide * FMath::Clamp(FMath::Abs(Launch.Y) - 142., 0., 36.), 0.));
            }
        }
        ApproachPoints = {BoardingStart.GetLocation(), BoardingDoor.GetLocation()};
        ApproachLength = FVector::Dist(ApproachPoints[0], ApproachPoints[1]);
        const bool Low = !PackRow && LowCockpit(ModelId);
        BoardingDuration = Low ? 2.16f : 1.22f;
        if (ModelId==TEXT("Calima")) BoardingDuration=3.04f;
        if (ActorHasTag(TEXT("PalmEV"))) BoardingDuration=PalmEVTransfer::Seconds(DoorSide,ModelId)/.76f;
        ApproachFraction = Low ? .24f : .19f;
        if (CalimaTransfer::Leaving) ApproachFraction = .14f;      // no steps to turn round in: only the door has to come home
        if (HasBoardingLegs())
        {
            PlanFootsteps();
            const float Across = FMath::Abs(BoardingSeat.GetLocation().Y - BoardingDoor.GetLocation().Y);
            BoardingDuration = 1.61f + FMath::Clamp((Across - 100.f) / 260.f, 0.f, .46f);
            ApproachFraction = .48f / BoardingDuration;
        }
        if (Falls > 25.)
        {
            const float Seated = PackRow && bHangs ? 1.31f : BoardingDuration * (1.f - ApproachFraction);
            // Let the trailing shoe clear the car, then give the knees a
            // separate recovery beat. Fall time varies with the height.
            const float Down = PackRow && bHangs ? .18f + FMath::Sqrt(float(Falls) / 745.f)
                : .32f + float(Falls) / 260.f;
            BoardingDuration = Seated + Down;
            ApproachFraction = Down / BoardingDuration;
        }
    };
    // The way out itself, played once before he starts: every part of him against whatever does not step aside.
    struct FWayKnown { float Side; FVector Place; bool bFree; FString Met; };
    struct FBystander { const APalmPed* Who; FVector At; double Radius, Half; };
    TArray<FBystander> Bystanders;
    if (bOwnFeet)
        for (TActorIterator<APalmPed> It(GetWorld()); It; ++It)
            if (It->GetActorEnableCollision() && FVector::DistSquared(It->GetActorLocation(), Probe.Model.GetLocation()) < FMath::Square(550.))
                Bystanders.Add({*It, It->GetActorLocation(), It->GetCapsuleComponent()->GetScaledCapsuleRadius(), It->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()});
    TArray<FWayKnown> Ways;
    const auto PlayWay = [&](float Side, const FVector& Place, FString* Met)
    {
        if (!LastStepIsFree(Probe, Lets, Side, Place, Met)) return false;
        ++Cost.Ways;
        const float WasSide = DoorSide;
        const FVector WasPlace = ExitCapsule;
        const FExitAlwaysState WasExit = GExit;
        const TGuardValue<bool> Quiet(CalimaTransfer::Rehearses, true);
        DoorSide = Side;
        ExitCapsule = Place;
        GExit = FExitAlwaysState();
        GExit.Car = this;
        GExit.bHangs = bHangs;
        LayOut();
        const TArray<FTransform> Bones = Rider->BoneSpaceTransforms;
        const FTransform Sits = Rider->GetRelativeTransform();
        FCollisionQueryParams Solid = ExitSolidQuery(Probe);
        Solid.IgnoreMask = Lets;
        // How far a shoe or a shin may be in what it met: his shoes are laid out for the ground and for the edge of a pavement, which is broad and no higher than one steps.
        // On an even slope a shoe held level goes in with one side of it. A post is no pavement, nor is another car, however low.
        const auto Gives = [&](const FHitResult& Is)
        {
            if (!Is.GetComponent() || Is.GetComponent()->GetCollisionObjectType() != ECC_WorldStatic) return 0.;
            const FVector At = Is.ImpactPoint;
            const double Foot = FMath::Min(Place.Z - Probe.Half - 4., Model.TransformPosition(FVector(0., Side * Probe.Body.Y, 0.)).Z);
            double Z[8], Top = -UE_BIG_NUMBER;
            for (int32 I = 0; I < 8; ++I)
            {
                FHitResult Hit;
                const FVector Spot(At.X + 20. * FMath::Cos(I * UE_DOUBLE_PI / 4.), At.Y + 20. * FMath::Sin(I * UE_DOUBLE_PI / 4.), Foot);
                Z[I] = Surface(Spot, Hit) && Hit.ImpactNormal.Z >= .65f && FMath::Abs(Hit.ImpactPoint.Z - Foot) <= 40. ? double(Hit.ImpactPoint.Z) : -UE_BIG_NUMBER;
                Top = FMath::Max(Top, Z[I]);
            }
            int32 Same = 0, Tread = 0;
            bool bEven = true;
            double Mean = 0., East = 0., North = 0.;
            for (int32 I = 0; I < 8; ++I) { Mean += Z[I] / 8.; East += Z[I] * FMath::Cos(I * UE_DOUBLE_PI / 4.) / 4.; North += Z[I] * FMath::Sin(I * UE_DOUBLE_PI / 4.) / 4.; }
            for (int32 I = 0; I < 8; ++I)
            {
                Same += Z[I] > Top - 3.;
                Tread += FMath::Abs(Z[I] - At.Z) < 1.5;             // a low strip with a kerb behind it is ground to tread on as well
                bEven = bEven && Z[I] > Foot - 40. && FMath::Abs(Z[I] - Mean - East * FMath::Cos(I * UE_DOUBLE_PI / 4.) - North * FMath::Sin(I * UE_DOUBLE_PI / 4.)) < 1.;       // all in one plane: no step between
            }
            if (bEven) return At.Z < Top + 1.5 ? 5.5 + 30. * FMath::Max(0., FMath::Sqrt(East * East + North * North) / 20. - .35) : 0.;       // steeper than 19 degrees his lower leg goes in further
            return (Same >= 3 && At.Z < Top + 1.5) || Tread >= 3 ? .1 : 0.;
        };
        const int32 Steps = FMath::CeilToInt(BoardingDuration * 20.f);
        FCollisionResponseParams Cars;
        Cars.CollisionResponse.SetResponse(ECC_WorldStatic, ECR_Ignore);
        // Several pictures at a time. First a box round each part of him over all of them, then over one, and only where that meets something every joint by itself.
        constexpr int32 Batch = 8;
        TArray<FExitMark> Shots[Batch + 1];
        // Between two pictures a knee or a shoe goes round, not straight: as far out as this. Near something three more pictures are played between the two.
        constexpr double Bow = 1.2;
        constexpr int32 Finer = 4;
        static_assert(CalimaTransfer::bLateDown, "Goes together with the later sole in PalmCalimaTransfer.inl: one without the other keeps him in the car too often, or lets his knee into the car below.");
        TArray<FExitMark> Mids[Finer + 1];
        // Climbing down from another car he swerves down to it as well.
        const bool bDrops = Model.InverseTransformPosition(Place).Z < Probe.Half + 4. - 15.;
        const auto Meets = [&](int32 From, int32 To, int32 Lot)
        {
            FBox Round(ForceInit);
            for (int32 Shot = From; Shot <= To; ++Shot)
                for (int32 Part = 0; Part < Shots[Shot - 1].Num(); ++Part)
                {
                    const FExitMark& Is = Shots[Shot][Part];
                    if (Lot < 0 ? Is.bLow : Is.Lot != Lot) continue;
                    const FVector At = Model.InverseTransformPosition(Is.At);
                    if (FMath::Abs(At.Y) < Probe.Body.Y - 4.) continue;
                    const FVector Before = Model.InverseTransformPosition(Shots[Shot - 1][Part].At), Wide(Is.Radius + Bow), Low(Is.Radius + Bow, Is.Radius + Bow, Is.Radius + (bDrops ? Bow : .1));          // else not further down: he walks on what is there
                    Round += At - Low; Round += At + Wide; Round += Before - Low; Round += Before + Wide;
                }
            if (!Round.IsValid) return false;
            ++Cost.Rough;
            return GetWorld()->OverlapBlockingTestByChannel(Model.TransformPosition(Round.GetCenter()), Model.GetRotation(), ECC_Pawn, FCollisionShape::MakeBox(Round.GetExtent()), Solid, Lot >= 7 ? Cars : FCollisionResponseParams::DefaultResponseParam);
        };
        bool bFree = true;
        const APalmPed* Beside = nullptr;
        for (int32 First = 0; First <= Steps + 1 && bFree; First += Batch)
        {
            const int32 Count = FMath::Min(Batch, Steps + 2 - First);
            for (int32 Shot = 1; Shot <= Count; ++Shot)
            {
                const int32 I = First + Shot - 1;
                if (I <= Steps) PoseBoarding(1.f - float(I) / Steps);
                else if (StandingBones.Num() == Rider->BoneSpaceTransforms.Num())
                {
                    // And as he stands there by himself afterwards.
                    Rider->BoneSpaceTransforms = StandingBones;
                    Rider->SetRelativeTransform((StandingOnActor * FTransform(FRotator(0, Yaw, 0), Place)).GetRelativeTransform(Model));
                    Rider->RefreshBoneTransforms();
                }
                MarkBody(*Rider, Model, Shots[Shot]);
                ++Cost.Poses;
            }
            // People step aside when he asks. Here it only is seen whether he would brush against one.
            for (int32 Shot = 1; Shot <= Count && !Beside && Bystanders.Num() > 0; ++Shot)
                for (int32 Part = 0; Part < Shots[Shot - 1].Num() && !Beside; ++Part)
                {
                    const FExitMark& Is = Shots[Shot][Part];
                    if (Is.Lot >= 7 || FMath::Abs(Model.InverseTransformPosition(Is.At).Y) < Probe.Body.Y - 4.) continue;
                    for (const FBystander& One : Bystanders)
                        for (const FVector& At : {Is.At, (Is.At + Shots[Shot - 1][Part].At) * .5})
                            if (FMath::Abs(At.Z - One.At.Z) < One.Half + Is.Radius && FVector::DistSquared2D(At, One.At) < FMath::Square(One.Radius + Is.Radius + 1.)) Beside = One.Who;
                }
            const bool bUpper = Meets(1, Count, -1);
            bool bNear[ExitLots];
            for (int32 Lot = 0; Lot < ExitLots; ++Lot) bNear[Lot] = (Lot >= 5 || bUpper) && Meets(1, Count, Lot);
            for (int32 Shot = 1; Shot <= Count && bFree; ++Shot)
            {
                const TArray<FExitMark>& Was = Shots[Shot - 1];
                const TArray<FExitMark>& Now = Shots[Shot];
                int8 Here[ExitLots];
                for (int32 Lot = 0; Lot < ExitLots; ++Lot) Here[Lot] = bNear[Lot] ? -1 : 0;
                bool bMids = false;
                for (int32 Part = 0; Part < Was.Num() && bFree; ++Part)
                {
                    int8& Lot = Here[Now[Part].Lot];
                    if (Lot < 0) Lot = Meets(Shot, Shot, Now[Part].Lot) ? 1 : 0;
                    if (Lot == 0) continue;
                    FHitResult Hit;
                    if (FMath::Abs(Model.InverseTransformPosition(Now[Part].At).Y) < Probe.Body.Y - 4.) continue;
                    const bool bCar = Now[Part].Lot >= 7;
                    const double More = First + Shot - 1 <= Steps ? Bow : 0.;
                    const FVector Lifted(0., 0., bDrops ? 0. : More);
                    const FCollisionResponseParams& Which = bCar ? Cars : FCollisionResponseParams::DefaultResponseParam;
                    ++Cost.Fine;
                    if (!GetWorld()->SweepSingleByChannel(Hit, Was[Part].At + Lifted, Now[Part].At + Lifted, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(Now[Part].Radius + More), Solid, Which)) continue;
                    // The last one is where he stands: nothing between.
                    const int32 Finely = First + Shot - 1 <= Steps ? Finer : 1;
                    if (!bMids && Finely > 1)
                    {
                        bMids = true;
                        Mids[0] = Was;
                        Mids[Finer] = Now;
                        for (int32 K = 1; K < Finer; ++K)
                        {
                            PoseBoarding(1.f - (First + Shot - 2 + float(K) / Finer) / Steps);
                            MarkBody(*Rider, Model, Mids[K]);
                            ++Cost.Poses;
                        }
                    }
                    for (int32 K = 1; K <= Finely && bFree; ++K)
                    {
                        // The marks on his shin are 8 mm wider than it is for what he swerves between two pictures. Between these he swerves less.
                        const float Wide = Now[Part].Radius - (Finely > 1 && Now[Part].bLow && Now[Part].Radius > 5.9f ? .5f : 0.f);
                        const FVector From = Finely > 1 ? Mids[K - 1][Part].At : Was[Part].At, To = Finely > 1 ? Mids[K][Part].At : Now[Part].At;
                        ++Cost.Fine;
                        if (!GetWorld()->SweepSingleByChannel(Hit, From, To, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(Wide), Solid, Which)) continue;
                        if (const double Give = !bCar && Now[Part].bLow ? Gives(Hit) : 0.; Give > 0.)
                        {
                            // What lies behind it counts as well: the same way again, that much higher.
                            const FVector Up(0., 0., Give);
                            const float Slim = Give > 2. ? 0.f : float(Give) + (Finely > 1 ? .2f : 0.f);
                            ++Cost.Fine;
                            if (!GetWorld()->SweepSingleByChannel(Hit, From + Up, To + Up, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(Wide - Slim), Solid)) continue;
                        }
                        bFree = false;
                        if (Met) *Met = GetNameSafe(Hit.GetActor());
                    }
                }
            }
            Shots[0] = Shots[Count];
        }
        SetDoorOpening(Side, 0.f);
        Rider->BoneSpaceTransforms = Bones;
        Rider->SetRelativeTransform(Sits);
        Rider->RefreshBoneTransforms();
        DoorSide = WasSide;
        ExitCapsule = WasPlace;
        GExit = WasExit;
        if (bFree && Beside && Met) *Met = GetNameSafe(Beside);
        return bFree;
    };
    // He asks after the same way more than once with the same key: it is played once.
    const auto WayIsFree = [&](float Side, const FVector& Place, FString* Met)
    {
        for (const FWayKnown& One : Ways)
            if (One.Side == Side && One.Place == Place)
            {
                if (Met) *Met = One.Met;
                return One.bFree;
            }
        FWayKnown Is{Side, Place, false, FString()};
        Is.bFree = PlayWay(Side, Place, &Is.Met);
        if (Met) *Met = Is.Met;
        Ways.Add(Is);
        return Is.bFree;
    };
    // Free, and nobody on it. A free way with a name to it is one on which somebody stands.
    const auto WayIsOpen = [&](float Side, const FVector& Place)
    {
        FString Who;
        return WayIsFree(Side, Place, &Who) && Who.IsEmpty();
    };
    // He keeps his seat, the view, the engine and the wheel.
    const auto Refuse = [&]
    {
        const auto PutBack = [&]
        {
            GExit = HadExit;
            GBoardHold = HadHold;
            BoardingDoor = HadDoor;
            BoardingStart = HadStart;
            ApproachPoints = HadPoints;
            ApproachLength = HadLength;
            BoardingDuration = HadSeconds;
            ApproachFraction = HadFraction;
        };
        ExitCapsule = HadPlace;
        DoorSide = HadSide;
        const float ReachX = Seat->bHasStand ? Seat->StandX : Road.bPalmettoPrototype ? 21.f : float(Seat->Pelvis.X) - 12.f;
        const float ReachY = Dimensions.Y * .5f + Probe.Radius + (bLift ? 27.f : !PackRow && ModelId==TEXT("Meteora") ? 25.f : 18.f);
        const FExitSide Left = LookAtExitSide(*this, Driver, Probe, GroundAt, WayIsFree, -1.f, ReachX, ReachY, bLift, bHangs), Right = LookAtExitSide(*this, Driver, Probe, GroundAt, WayIsFree, 1.f, ReachX, ReachY, bLift, bHangs);
        PutBack();
        const double Now = GetWorld()->GetTimeSeconds();
        if ((Left.bWalkers || Right.bWalkers) && Throttle <= .1f)
        {
            // Only somebody on foot is in the way. He asks them aside from his seat, for a moment, and tries again by himself.
            if (GExitAsks.Get() != this || Now > GExitAsksUntil + .5) { GExitAsks = this; GExitAsksUntil = Now + ExitWaits; GExitAskSteps.Reset(); }
            if (Now < GExitAsksUntil)
            {
                GExitAskAt.Reset();
                GExitLooked = Now;
                for (const FExitSide* One : {&Left, &Right})
                    if (One->bWalkers)
                        for (const float Along : {0.f, 70.f, 130.f, -70.f, -140.f})        // the panel of the coupe wants all of its length free
                            if (bLift || Along >= 0.f) GExitAskAt.Add(One->Point + Probe.Model.TransformVectorNoScale(FVector(Along, 0., 0.)));
                for (const FVector& At : GExitAskAt) AskWalkersAside(Probe, At, GExitAskSteps);
                WantsOutUntil = Now + .5;
                return false;
            }
        }
        if (GExitAsks.Get() == this) GExitAsks = nullptr;         // the next F asks them again, however soon it comes
        TellExitRefused(*this, *ModelId, TEXT("f"), bLift, Left, Right, Driver, bHangs);
        return false;
    };
    bool bDoor = false;
    // A slanting crash has drawn the body to one side, and with it the door and his way out of it. He takes the side on which that way is free;
    // where neither is, it is no reason to keep him in: he goes as he would from any car.
    const bool bAskew = !bLift && !bHangs && FMath::Abs(Hull->GetComponentTransform().InverseTransformPosition(Probe.Model.GetLocation()).Y) > 5.;
    if ((bLift || bHangs || bAskew) && bOwnFeet)
    {
        // Each side by itself: the panel, the way of his body past it, the place where he stands. His own side first.
        for (const float Side : {OwnSide, -OwnSide})
        {
            FVector Stand;
            float Found = 0.f;
            FHitResult Under;
            if (bDoor || !SelectDoor(Driver, Side, Stand, Found) || Found != Side || !GroundAt(Stand - FVector(0., 0., Probe.Half + 4.), Under) || !WayIsOpen(Side, Stand)) continue;
            ExitCapsule = Stand;
            DoorSide = Side;
            bDoor = true;
        }
    }
    if (!bDoor && !((bLift || bHangs) && bOwnFeet)) bDoor = SelectDoor(Driver, OwnSide, ExitCapsule, DoorSide);
    // At a kerb test the same collision channel and height interval as
    // the walking layer. A tall road probe alone will miss a shoe hanging
    // over the edge and can hit street furniture above him instead.
    if (bDoor && bOwnFeet && !bLift && !bHangs && !bAskew && !PackRow && LowCockpit(ModelId)
        && FPalmBoardNewB::StepsOverKerb() && Rider && Rider->GetSkinnedAsset()
        && StandingBones.Num() == Rider->GetSkinnedAsset()->GetRefSkeleton().GetNum())
    {
        const FReferenceSkeleton& Ref = Rider->GetSkinnedAsset()->GetRefSkeleton();
        const FRotator Face(0., Yaw, 0.);
        const FVector Outward = Face.RotateVector(FVector(0., DoorSide, 0.)), Along = Face.Vector();
        const double FromZ = ExitCapsule.Z - Probe.Half - 4.;
        FCollisionQueryParams StepQuery(SCENE_QUERY_STAT(PalmKerbExit), false, this);
        StepQuery.AddIgnoredActor(Driver);
        StepQuery.IgnoreMask = Lets;
        const FCollisionResponseParams Answer(Driver->GetCapsuleComponent()->GetCollisionResponseToChannels());
        const auto UnderShoe = [&](const FVector& At, FHitResult& Hit)
        {
            return GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0., 0., 40.), At - FVector(0., 0., 58.),
                ECC_Pawn, StepQuery, Answer) && !Hit.bStartPenetrating && Hit.ImpactNormal.Z > .72;
        };
        const auto IsSupported = [&](const FVector& Center)
        {
            const double Z = Center.Z - Probe.Half - 4.;
            FHitResult Under;
            if (!UnderShoe(FVector(Center.X, Center.Y, Z), Under) || FMath::Abs(Under.ImpactPoint.Z - Z) > 3.) return false;
            const auto Fits = [&](const FVector& XY)
            {
                FHitResult Sole;
                return UnderShoe(FVector(XY.X, XY.Y, Z), Sole) &&
                    FMath::Abs(FVector::DotProduct(Sole.ImpactPoint - Under.ImpactPoint, Under.ImpactNormal)) < 2.5;
            };
            // Leave room for the first shift of weight into the idle cycle.
            for (double Offset : {-19., 19.})
                if (!Fits(Center + Outward * Offset)) return false;
            const FTransform Stand = StandingOnActor * FTransform(Face, Center);
            for (const TCHAR* Bone : {TEXT("foot_l"), TEXT("ball_l"), TEXT("foot_r"), TEXT("ball_r")})
            {
                const FVector At = Stand.TransformPosition(CalimaTransfer::Held(Ref, StandingBones, Bone).GetLocation());
                for (double Offset : {-5., 5.})
                    if (!Fits(At + Outward * Offset)) return false;
            }
            return true;
        };
        const bool bFlat = IsSupported(ExitCapsule);
        if (GPalmBoardWalkTrace) UE_LOG(LogTemp, Display, TEXT("PALM_KERB_TEST id=%s side=%s at=%.1f,%.1f,%.1f flat=%d"),
            *ModelId, DoorSide < 0 ? TEXT("L") : TEXT("R"), ExitCapsule.X, ExitCapsule.Y, FromZ, int(bFlat));
        if (!bFlat)
        {
            const FCollisionShape StepShape = FCollisionShape::MakeCapsule(Probe.Radius, Probe.Half);
            const auto ClearStep = [&](double SideStep, double AlongStep)
            {
                const FVector There = ExitCapsule + Outward * SideStep + Along * AlongStep;
                FHitResult Pad;
                if (!GroundAt(FVector(There.X, There.Y, FromZ), Pad) || Pad.ImpactNormal.Z < .72 ||
                    FMath::Abs(Pad.ImpactPoint.Z - FromZ) > 24.) return false;
                const FVector StepEnd(There.X, There.Y, Pad.ImpactPoint.Z + Probe.Half + 4.);
                if (!IsSupported(StepEnd) || !DoorIsClear(Driver, StepEnd) ||
                    StandsOnPost(Probe, Lets, Pad.ImpactPoint, false, [this](const FVector& At, FHitResult& Hit) { return Surface(At, Hit); })) return false;
                // Clear the riser, then sweep the whole route at the higher level.
                const double SweepZ = FMath::Max(StepEnd.Z, ExitCapsule.Z);
                const FVector A(ExitCapsule.X, ExitCapsule.Y, SweepZ), B(StepEnd.X, StepEnd.Y, SweepZ);
                const auto Blocked = [&](const FVector& From, const FVector& To)
                {
                    return !From.Equals(To, .01) && GetWorld()->SweepTestByChannel(From, To, FQuat::Identity, ECC_Pawn, StepShape, StepQuery, Answer);
                };
                if (Blocked(ExitCapsule, A) || Blocked(A, B) || Blocked(B, StepEnd)) return false;
                UE_LOG(LogTemp, Display, TEXT("PALM_KERB_EXIT id=%s side=%s step_cm=%.0f along_cm=%.0f rise_cm=%.1f"), *ModelId,
                    DoorSide < 0 ? TEXT("L") : TEXT("R"), SideStep, AlongStep, StepEnd.Z - ExitCapsule.Z);
                ExitCapsule = StepEnd;
                return true;
            };
            // Next to a bin or a bollard, try a short diagonal step towards
            // the back of the door before walking towards its open panel.
            for (int32 N = 1; N <= 9; ++N)
            {
                const double Out = N * 6.;
                if (ClearStep(Out, 0.) || (N >= 3 && (ClearStep(Out, -16.) || ClearStep(Out, 12.)))) break;
            }
        }
    }
    if (!bDoor)
    {
        if (!ExitAlwaysOn()) return bOwnFeet ? Refuse() : false;
        // Well away from any post. Only where there is no such place for him he makes do with one that is clear of him by a hand.
        int32 MakeDo = 2;
        const auto& Floor = GroundAt;
        constexpr int32 FineTried = 4;           // of the places in between he plays through that many at each door, no more
        int32 Fine[2] = {0, 0};
        const auto Goes = [&](float Side, const FVector& Place, const FVector& Ground, bool bFine)
        {
            if (!bLift || !bOwnFeet || MakeDo > 1) return !bFine;
            int32& Tried = Fine[Side < 0.f ? 0 : 1];
            if (bFine && Tried >= FineTried) return false;
            const int32 Known = Ways.Num();
            const bool bGoes = (!StandsOnPost(Probe, Lets, Ground, MakeDo > 0, [this](const FVector& Near, FHitResult& Is) { return Surface(Near, Is); }) && WayIsOpen(Side, Place));
            if (bFine) Tried += Ways.Num() - Known;
            return bGoes;
        };

        struct FSide { float Side = 0.f; FVector Point = FVector::ZeroVector; bool bFloor = false; int32 Walkers = 0, Solid = 0; float Room = 0.f; bool bLift = true; };
        FSide Sides[2];
        const FCollisionQueryParams SolidQuery = ExitSolidQuery(Probe);
        for (int32 Index = 0; Index < 2; ++Index)
        {
            FSide& S = Sides[Index];
            S.Side = (Seat->Pelvis.Y > 0 ? 1.f : -1.f) * (Index == 0 ? 1.f : -1.f);
            const float Width = Dimensions.Y * .5f + Probe.Radius + (ModelId==TEXT("Calima") ? 27.f : !PackRow && ModelId==TEXT("Meteora") ? 25.f : 18.f);
            const float DoorX = Seat->bHasStand ? Seat->StandX : Road.bPalmettoPrototype ? 21.f : float(Seat->Pelvis.X) - 12.f;
            S.Point = OffOwnBox(Probe.Own, Probe.Box, Probe.Radius, Probe.Model.TransformPosition(FVector(DoorX, S.Side * Width, 0)));
            FHitResult Ground;
            S.bLift = ModelId!=TEXT("Calima") || LiftRoom(*this,Driver,Probe.Model,S.Side);
            S.bFloor = GroundAt(S.Point, Ground) && Ground.ImpactNormal.Z >= .65f && FMath::Abs(Ground.ImpactPoint.Z - S.Point.Z) <= 75.f;
            S.Point.Z = (S.bFloor ? Ground.ImpactPoint.Z : S.Point.Z) + Probe.Half + 4.f;
            if (S.bFloor) ExitBlockers(Probe, S.Point, S.Walkers, S.Solid); else S.Solid = 1;

            const FVector Mid = Probe.Model.TransformPosition(FVector(DoorX, 0, 0)), Out = Probe.Model.TransformPosition(FVector(DoorX, S.Side * (Dimensions.Y * .5f + ExitReach), 0));
            FHitResult Wall;
            S.Room = ExitReach;
            if (GetWorld()->SweepSingleByChannel(Wall, FVector(Mid.X, Mid.Y, S.Point.Z), FVector(Out.X, Out.Y, S.Point.Z), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(12.f), SolidQuery))
                S.Room = FMath::Clamp(Wall.Distance + 12.f - float(Dimensions.Y) * .5f, 0.f, ExitReach);
        }
        int32 Take = INDEX_NONE, Group = 0;
        float Moved = 0.f;

        for (int32 Index = 0; Index < 2 && Take == INDEX_NONE; ++Index)
            if (Sides[Index].bLift && Sides[Index].bFloor && Sides[Index].Solid == 0 && Sides[Index].Walkers > 0
                && (!(bLift || bHangs) || !bOwnFeet)) Take = Index;
        if (Take != INDEX_NONE)
        {
            Plan.Why = 1;
            Plan.DoorPoint = ExitCapsule = Sides[Take].Point;
        }
        else
        {

            const int32 More = Sides[1].bLift!=Sides[0].bLift ? int32(Sides[1].bLift) :
                Sides[1].Room > Sides[0].Room + 1.f ? 1 : 0;
            for (const int32 Pass : {0, 1, 2})
            {
            if (Take != INDEX_NONE || (Pass < 2 && !(bLift && bOwnFeet))) continue;
            MakeDo = Pass;
            // Rather up on something beside the door than shut in the car.
            for (const float Side : {OwnSide, -OwnSide})
            {
                if (Pass < 2 || Take != INDEX_NONE || !(bLift && bOwnFeet)) continue;
                const TGuardValue<bool> Any(GExitAnyStand, true);
                FVector Stand;
                float Found = 0.f;
                FHitResult Under;
                if (!SelectDoor(Driver, Side, Stand, Found) || Found != Side || !GroundAt(Stand - FVector(0., 0., Probe.Half + 4.), Under) || !WayIsOpen(Side, Stand)) continue;
                Take = Sides[0].Side == Side ? 0 : 1;
                Plan.Why = 2;
                Plan.DoorPoint = ExitCapsule = Stand;
                Moved = 0.f;
                Group = 0;
            }
            if (Take != INDEX_NONE) continue;
            for (const int32 Index : {More, 1 - More})
            {
                FVector Place;
                if (bLift && bOwnFeet && !Sides[Index].bLift) continue;
                if (bLift && bOwnFeet && MakeDo == 1 && Sides[Index].bFloor && Sides[Index].Solid == 0
                    && Goes(Sides[Index].Side, Sides[Index].Point, Sides[Index].Point - FVector(0., 0., Probe.Half + 4.), false))
                {
                    Place = Sides[Index].Point;
                    Moved = 0.f;
                    Group = 0;
                }
                else if (!FindExitPlace(Probe, Floor, Sides[Index].Side, FVector2D(Probe.Model.InverseTransformPosition(Sides[Index].Point)), Place, Moved, Group, !bOwnFeet ? -1.f : bLift ? ExitBeside : 60.f,
                    [&](const FVector& At, const FHitResult& Ground, bool bFine) { return Goes(Sides[Index].Side, At, Ground.ImpactPoint, bFine); })) continue;
                // On his own feet only to a place beside this very door.
                if (bOwnFeet && (Group != 0 || Moved > (bLift ? ExitBeside : 60.f) || ((bLift || bHangs) && !WayIsOpen(Sides[Index].Side, Place)))) continue;
                Take = Index;
                Plan.Why = 2;
                Plan.DoorPoint = Sides[Index].Point;
                Plan.DoorPoint.Z = Place.Z;
                ExitCapsule = Place;
                break;
            }
            }
        }
        if (Take != INDEX_NONE || GExitAsks.Get() != this || GetWorld()->GetTimeSeconds() >= GExitAsksUntil)        // once, not with every try while he waits
        UE_LOG(LogTemp, Display, TEXT("PALM_EXITPLAN id=%s why=%s side=%s walkers=%d,%d solid=%d,%d floor=%d,%d room=%.0f,%.0f first=%s moved_cm=%.0f group=%d"), *ModelId,
            Take == INDEX_NONE ? TEXT("none") : Plan.Why == 1 ? TEXT("walkers") : TEXT("solid"), Take == INDEX_NONE ? TEXT("-") : Sides[Take].Side < 0.f ? TEXT("L") : TEXT("R"),
            Sides[0].Walkers, Sides[1].Walkers, Sides[0].Solid, Sides[1].Solid, Sides[0].bFloor ? 1 : 0, Sides[1].bFloor ? 1 : 0, Sides[0].Room, Sides[1].Room,
            Sides[0].Side < 0.f ? TEXT("L") : TEXT("R"), Moved, Group);
        if (Take == INDEX_NONE && bOwnFeet)
        {
            // Neither door leads anywhere. The roof, the rubble or the other end of the car is no way out: he would just be there from one picture to the next.
            if (bLift || bHangs) return Refuse();
            Take = Sides[1].Room > Sides[0].Room + 1.f ? 1 : 0;         // among other cars the narrow way out may still do for him, below
            Plan.Why = 2;
            Plan.DoorPoint = ExitCapsule = Sides[Take].Point;
            Moved = ExitReach;
        }
        if (Take == INDEX_NONE && GPalmExitAlways >= 2)
        {

            const int32 MoreRoom = Sides[1].Room > Sides[0].Room + 1.f ? 1 : 0;
            FVector Place = FVector::ZeroVector;
            int32 Where = 0;
            bool bOff = true;
            const UPrimitiveComponent* On = nullptr;
            float FloorZ = 0.f;

            for (const float Within : {ExitRubbleNear, 0.f, ExitReach})
            {
                if (Within <= 0.f)
                {
                    if (!FindCarTopPlace(Probe, Place, Where, bOff, On, FloorZ)) continue;
                    Take = MoreRoom;
                    Moved = float(FVector::Dist2D(Sides[Take].Point, Place));
                }
                else for (const int32 Index : {MoreRoom, 1 - MoreRoom})
                {
                    if (!FindRubblePlace(Probe, Floor, Sides[Index].Side, FVector2D(Probe.Model.InverseTransformPosition(Sides[Index].Point)), Within, Place, Moved, Where, On, FloorZ)) continue;
                    Take = Index;
                    break;
                }
                if (Take != INDEX_NONE) break;
            }
            UE_LOG(LogTemp, Display, TEXT("PALM_EXITPLAN2 id=%s where=%s side=%s off=%d moved_cm=%.0f place=%.1f,%.1f,%.1f car_top=%.1f roof_drawn=%.1f floor=%.1f on=%s"), *ModelId,
                Take == INDEX_NONE ? TEXT("none") : ExitWhereName(Where), Take == INDEX_NONE ? TEXT("-") : Sides[Take].Side < 0.f ? TEXT("L") : TEXT("R"), bOff ? 1 : 0, Moved,
                Place.X, Place.Y, Place.Z, Probe.TopZ, Probe.RoofZ, FloorZ, On ? *On->GetOwner()->GetName() : TEXT("-"));
            if (Take == INDEX_NONE && GPalmExitAlways >= 3)
            {

                Take = MoreRoom;
                bOff = true;
                FindLeastBadPlace(Probe, *ModelId, TEXT("f"), FVector2D(Probe.Model.InverseTransformPosition(Sides[Take].Point)), Place, Moved, Where, On, FloorZ);
            }
            if (Take != INDEX_NONE)
            {
                Plan.Why = 2;
                Plan.Where = Where;
                Plan.Floor = On;
                Plan.FloorZ = FloorZ;
                Plan.DoorPoint = Sides[Take].Point;
                ExitCapsule = Place;
            }
        }
        if (Take == INDEX_NONE) return false;
        DoorSide = Sides[Take].Side;
        PlaceFromDoor = Plan.Why == 2 ? Moved : 0.f;
    }
    else Plan.DoorPoint = ExitCapsule;
    // With the car on top of another, a low pavement can be well inside
    // the closing arc in plan view. Land behind the trailing edge. A
    // checked drop is preferable to a slide to a distant exit afterwards.
    if (bOwnFeet && bHangs && PackRow && Plan.Where == 0 && PlaceFromDoor <= 60.f)
    {
        const auto* Panel = DoorSide < 0.f ? LeftDoor.Get() : RightDoor.Get();
        const FVector At = Model.InverseTransformPosition(ExitCapsule);
        const double Reach = LeafReach(DoorSide);
        if (Panel && Reach > 0. && At.Z < Probe.Half - 21.)
        {
            const FVector Hinge = Panel->GetRelativeLocation();
            const double Behind = Hinge.X - Reach - 30.;
            // This is a two-dimensional search along the street, including
            // the roll and pitch needed to put the point back on the ground.
            const auto SafePad = [&](double X, double Width)
            {
                const FVector Near = Model.TransformPosition(FVector(X, DoorSide * Width, At.Z));
                if (FVector::DistSquared2D(Near, ExitCapsule) > FMath::Square(145.) ||
                    InOwnBox(Probe.Own, Probe.Box, Probe.Radius, Near)) return false;
                FHitResult Pad;
                if (!GroundAt(Near - FVector(0., 0., Probe.Half), Pad) || Pad.ImpactNormal.Z < .72 ||
                    FMath::Abs(Pad.ImpactPoint.Z + Probe.Half + 4. - ExitCapsule.Z) > 29.) return false;
                const FVector End(Near.X, Near.Y, Pad.ImpactPoint.Z + Probe.Half + 4.);
                if (!DoorIsClear(Driver, End) || StandsOnPost(Probe, Lets, Pad.ImpactPoint, false,
                        [this](const FVector& Test, FHitResult& Hit) { return Surface(Test, Hit); }) ||
                    !WayIsOpen(DoorSide, End)) return false;
                UE_LOG(LogTemp, Display, TEXT("PALM_DROP_PAD id=%s back=%.1f width=%.1f reach=%.1f step=%.1f"),
                    *ModelId, At.X - X, Width, Reach, FVector::Dist2D(End, ExitCapsule));
                ExitCapsule = End;
                Plan.DoorPoint = End;
                return true;
            };
            if (At.X > Behind)
            {
                const double Width = FMath::Max(FMath::Abs(At.Y), FMath::Abs(Hinge.Y) + 64.);
                for (double Across : {0., 16., 32., 48.})
                    if (SafePad(Behind, Width + Across) || SafePad(Behind + 18., Width + Across)) break;
            }
        }
    }
    Plan.Car = this;
    Plan.Began = GetWorld()->GetTimeSeconds();
    Plan.bFarPlace = Plan.Why == 2 && (PlaceFromDoor > 60.f || Plan.Where >= 2);
    const bool bNowhere = bOwnFeet && Plan.bFarPlace;
    if (Plan.bFarPlace && GPalmExitSlide != 0 && !bLift)
    {

        const auto* Leaf = DoorSide < 0.f ? LeftDoor.Get() : RightDoor.Get();
        const float Reach = LeafReach(DoorSide);
        if (Leaf && Reach > 0.f)
        {
            FExitProbe DoorProbe;
            DoorProbe.World = GetWorld();
            DoorProbe.Car = this;
            DoorProbe.Hero = Driver;
            const FCollisionQueryParams SolidForDoor = ExitSolidQuery(DoorProbe);
            const FTransform ModelNow = ModelRoot->GetComponentTransform();
            const FVector Hinge = Leaf->GetRelativeLocation();
            Plan.DoorMax = 0.f;
            for (int32 Tenth = 1; Tenth <= 10; ++Tenth)
            {
                const float LeafYaw = FMath::DegreesToRadians(180.f - DoorSide * 66.f * Tenth * .1f);
                FVector From = ModelNow.TransformPosition(Hinge), To = ModelNow.TransformPosition(Hinge + FVector(FMath::Cos(LeafYaw), FMath::Sin(LeafYaw), 0.) * Reach);
                bool bMeets = false;
                for (const float Below : {0.f, 45.f})
                {
                    From.Z = To.Z = Plan.DoorPoint.Z - Below;
                    FHitResult Met;
                    bMeets |= GetWorld()->LineTraceSingleByChannel(Met, From, To, ECC_Pawn, SolidForDoor);
                }
                if (bMeets) break;
                Plan.DoorMax = Tenth * .1f;
            }
        }
    }
    Plan.bHangs = bHangs;
    GExit = Plan;
    LayOut();
    bool bByTheDoor = Plan.Why == 0 && !bHangs && FPalmBoardNewB::BeginOut(*this);
    if (!bByTheDoor && !bHangs && ModelId!=TEXT("Calima") && FPalmBoardNewB::TriesBothDoors())
    {
        // Among cars that have stopped all round his: either door does, his own first, before he gets out the old way.
        const FVector WasPlace = ExitCapsule;
        const float WasSide = DoorSide, Own = Seat->Pelvis.Y > 0 ? 1.f : -1.f;
        const float DoorX = Seat->bHasStand ? Seat->StandX : Road.bPalmettoPrototype ? 21.f : float(Seat->Pelvis.X) - 12.f;
        for (const float Side : {Own, -Own})
        {
            FHitResult Ground;
            const FVector Point = Model.TransformPosition(FVector(DoorX, Side * (Dimensions.Y * .5f + Driver->GetCapsuleComponent()->GetScaledCapsuleRadius() + (ModelId==TEXT("Calima") ? 27.f : !PackRow && ModelId==TEXT("Meteora") ? 25.f : 18.f)), 0.));
            if (bByTheDoor || (Plan.Why == 0 && Side == WasSide) || !Surface(Point, Ground)) continue;
            GExit = FExitAlwaysState();
            GExit.Car = this;
            GExit.Began = Plan.Began;
            DoorSide = Side;
            ExitCapsule = FVector(Point.X, Point.Y, Ground.ImpactPoint.Z + Driver->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 4.f);
            LayOut();
            bByTheDoor = FPalmBoardNewB::BeginOut(*this);
        }
        if (!bByTheDoor)
        {
            GExit = Plan;
            DoorSide = WasSide;
            ExitCapsule = WasPlace;
            LayOut();
        }
        else UE_LOG(LogTemp, Display, TEXT("PALM_BOARD_OUT2 id=%s side=%s was=%s why=%d"), *ModelId, DoorSide > 0.f ? TEXT("R") : TEXT("L"), WasSide > 0.f ? TEXT("R") : TEXT("L"), Plan.Why);
    }
    if (!bByTheDoor && bNowhere)
    {
        return Refuse();
    }
    if (bByTheDoor) GExit.DoorPoint = ExitCapsule;
    BoardingController = PC;
    BoardingPhase = EBoardingPhase::Exit;
    BoardingTime = 0.f;
    bPlayedDoorOpen = false;
    Speed = VerticalSpeed = Throttle = Steering = 0.f;
    bBrake = bDescend = false;
    Road.ResetMotion();
    return true;
}

FTransform APalmVehicle::ApproachPose(float Travel) const
{
    FTransform Root = Mix(BoardingStart, BoardingDoor, Travel);
    double Remaining = ApproachLength * Travel;
    for (int32 I = 1; I < ApproachPoints.Num(); ++I)
    {
        const FVector A = ApproachPoints[I-1], B = ApproachPoints[I];
        const double Length = FVector::Distance(A,B);
        if (Remaining > Length && I+1 < ApproachPoints.Num())
        {
            Remaining -= Length;
            continue;
        }
        Root.SetLocation(FMath::Lerp(A,B,FMath::Clamp(Remaining / FMath::Max(Length,.001),0.,1.)));

        if (Length > 8. && ApproachLength > 130.f)
        {
            FVector Heading = (B-A).GetSafeNormal2D();
            if (I+1 < ApproachPoints.Num())
                Heading += (ApproachPoints[I+1]-B).GetSafeNormal2D() * FMath::Clamp(1.-(Length-Remaining)/60.,0.,1.);
            if (I>1)
                Heading += (A-ApproachPoints[I-2]).GetSafeNormal2D() * FMath::Clamp(1.-Remaining/60.,0.,1.);
            const FQuat Facing = Heading.Rotation().Quaternion() * StandingOnActor.GetRotation();
            const float Turn = Ramp(Travel,0.f,.32f) * (1.f-Ramp(Travel,.60f,1.f));
            Root.SetRotation(FQuat::Slerp(Root.GetRotation(),Facing,Turn));
        }
        break;
    }
    return Root;
}

void APalmVehicle::PlanFootsteps()
{

    const int32 Count = 2 * FMath::Clamp(FMath::CeilToInt(ApproachLength / 68.f),1,12);
    const FTransform Model = ModelRoot->GetComponentTransform();
    const int32 Outside = DoorSide < 0.f ? 0 : 1;
    for (int32 Leg = 0; Leg < 2; ++Leg)
    {
        TArray<FTransform>& Plants = FootPlants[Leg];
        Plants.Reset(Count + 1);
        FTransform Plant = StandingFeet[Leg] * BoardingStart;
        Plants.Add(Plant);
        for (int32 I = 0; I < Count; ++I)
        {
            const bool bSwing = (I % 2 == 0) == (Leg != Outside);
            if (bSwing)
            {
                const float Landing = I >= Count-2 ? 1.f : (float(I)+1.4f)/Count;
                Plant = StandingFeet[Leg] * ApproachPose(Landing);
                FVector World = Model.TransformPosition(Plant.GetLocation());
                FHitResult Floor;
                if (Surface(World,Floor) && Floor.ImpactNormal.Z > .62f)
                {
                    World.Z = Floor.ImpactPoint.Z + SoleHeight[Leg];
                    Plant.SetLocation(Model.InverseTransformPosition(World));
                }
            }
            Plants.Add(Plant);
        }
    }
}

void APalmVehicle::PoseBoarding(float IntoSeat)
{
    if (HasBoardingLegs())
    {
        PosePalmettoBoarding(IntoSeat);
        return;
    }
    const bool Low = !PackRow && LowCockpit(ModelId);
    const bool Lift = ModelId==TEXT("Calima");
    if (Lift) CalimaTransfer::Steady(ModelRoot->GetComponentTransform(),DoorSide,BoardingStart,BoardingDoor,ApproachPoints);
    const float Approach = Ramp(IntoSeat, 0.f, ApproachFraction);
    const float SeatPhase = FMath::Clamp((IntoSeat - ApproachFraction) / (1.f - ApproachFraction), 0.f, 1.f);
    const bool Steps = Lift && SeatPhase<=0.f && ApproachFraction>0.f && ApproachLength<=80.f;
    // When the chassis is resting on another vehicle the last part is a
    // short drop outside the door. The collision rehearsal takes this path too.
    const bool bDrop = PackRow && GExit.bHangs && GExit.Car.Get() == this && ApproachLength > 25.f &&
        (CalimaTransfer::Rehearses || BoardingPhase != EBoardingPhase::Enter);
    // Ease off the seat while the hand is still braced. With no step
    // under the open door, the leading foot cannot hold a standing pose.
    const FVector UpInCar = bDrop ? ModelRoot->GetComponentTransform().InverseTransformVectorNoScale(FVector::UpVector)
        : FVector::UpVector;
    const FVector Landing = BoardingStart.GetLocation() - BoardingDoor.GetLocation();
    const double Height = FMath::Max(0., -FVector::DotProduct(UpInCar, Landing));
    const double Release = FMath::Min(Height * .36, 31.);
    const float Shoulder = FMath::Clamp(1.f - SeatPhase / .365f, 0.f, 1.f);
    const double Slip = Release * Shoulder * Shoulder * (1.85 - .85 * Shoulder);
    const float Travel = bDrop ? FMath::Clamp(1.f - IntoSeat / ApproachFraction, 0.f, 1.f) : 0.f;
    const float Contact = bDrop ? FMath::Clamp(1.f - .18f / (BoardingDuration * ApproachFraction), .51f, .83f) : 1.f;
    float Opening = bDrop ? Ramp(IntoSeat, .006f, ApproachFraction * .54f) *
        (1.f - Ramp(SeatPhase, .64f, .99f)) : BoardingDoorFraction(IntoSeat);
    if (Lift && BoardingPhase==EBoardingPhase::Exit) Opening=FMath::Min(Opening,GExit.DoorMax);
    SetDoorOpening(DoorSide,Opening);
    FTransform Root = Mix(BoardingStart, BoardingDoor, Approach);
    if (bDrop)
    {
        // Clear the rear edge of the open panel before straightening. Lead
        // with the outside leg and keep the pelvis under the roof rail.
        const float Through = Ramp(SeatPhase, .09f, .87f);
        const float Braced = Ramp(SeatPhase, .015f, .3f) * (1.f - Ramp(SeatPhase, .68f, .94f));
        Root = Mix(BoardingDoor, BoardingSeat, Through);
        const double Back = FMath::Clamp(BoardingDoor.GetLocation().X + 58., 0., 25.);
        Root.AddToTranslation(FVector(-Back * Braced, 0., -10.f * Braced));
        Root.AddToTranslation(-UpInCar * Slip);
        if (Travel > 0.f)
        {
            // Preserve the downward velocity on release. Drive only the
            // vertical part ballistically, even on a tilted vehicle.
            const float Fall = FMath::Min(1.f, Travel / Contact);
            const double Along = Ramp(Fall, 0.f, 1.f);
            const double Velocity = 1.15 * Release / (.365 * (1. - ApproachFraction) * BoardingDuration);
            const double Lead = FMath::Min((Height - Release)*.65, Velocity * Contact * ApproachFraction * BoardingDuration);
            const double Descent = Release + Fall * (Lead + (Height - Release - Lead) * Fall);
            const FVector Vertical = UpInCar * FVector::DotProduct(UpInCar, Landing);
            Root = Mix(BoardingDoor, BoardingStart, Along);
            Root.SetLocation(BoardingDoor.GetLocation() + (Landing - Vertical) * Along +
                (Height > .01 ? Vertical * (Descent / Height) : Vertical * Along));
        }
    }
    else if (IntoSeat < ApproachFraction)
    {
        double Remaining = ApproachLength * Approach;
        for (int32 Index = 1; Index < ApproachPoints.Num(); ++Index)
        {
            const FVector A = ApproachPoints[Index - 1], B = ApproachPoints[Index];
            const double Segment = FVector::Distance(A, B);
            if (Remaining <= Segment || Index == ApproachPoints.Num() - 1)
            {
                Root.SetLocation(FMath::Lerp(A, B, FMath::Clamp(Remaining / FMath::Max(Segment, .001), 0., 1.)));
                if (!Steps && Segment > 8. && ApproachLength > 40.f)       // two steps to the side need no turn: his shoes would not follow it
                {
                    FVector Heading = (B - A).GetSafeNormal2D();
                    if (Index + 1 < ApproachPoints.Num())
                    {
                        const float NearCorner = FMath::Clamp(1.f - float((Segment - Remaining) / 36.), 0.f, 1.f);
                        Heading += (ApproachPoints[Index + 1] - B).GetSafeNormal2D() * NearCorner;
                    }
                    if (Index > 1)
                    {
                        const float NearCorner = FMath::Clamp(1.f - float(Remaining / 36.), 0.f, 1.f);
                        Heading += (A - ApproachPoints[Index - 2]).GetSafeNormal2D() * NearCorner;
                    }
                    const FQuat WalkFacing = Heading.Rotation().Quaternion() * StandingOnActor.GetRotation();
                    const float Turn = Ramp(Approach, 0.f, .14f) * (1.f - Ramp(Approach, .66f, .99f));
                    Root.SetRotation(FQuat::Slerp(Root.GetRotation(), WalkFacing, Turn));
                }
                break;
            }
            Remaining -= Segment;
        }
    }
    else if (Lift)
    {
        // The centre console is a second slide after the driver has folded
        // under the roof. Move behind the raised panel, not along its edge.
        Root = Mix(BoardingDoor,BoardingSeat,Ramp(SeatPhase,.22f,.68f));
        const FVector A=BoardingDoor.GetLocation(), B=BoardingSeat.GetLocation();
        const float Lower=Ramp(SeatPhase,.21f,.61f);
        const float Slide=Ramp(SeatPhase,.27f,.775f);
        const float Settle=Ramp(SeatPhase,.35f,.79f);
        const double Bow=Ramp(SeatPhase,.17f,.39f)*(1.-Ramp(SeatPhase,.5f,.72f));
        Root.SetLocation({FMath::Lerp(A.X,B.X,Settle),FMath::Lerp(A.Y,B.Y,Slide),
            FMath::Lerp(A.Z,B.Z,Lower)-3.*Bow});
    }
    else if (Low)
    {
        // Pass behind the swing of the leading edge. Fold into the seat
        // outside the roof line, then slide the hips across the threshold.
        const float Across = Ramp(SeatPhase, .18f, .85f);
        Root = Mix(BoardingDoor, BoardingSeat, Across);
        const float Tuck = Ramp(SeatPhase, .04f, .42f) * (1.f - Ramp(SeatPhase, .53f, .89f));
        Root.AddToTranslation(FVector(-15.f * Tuck, DoorSide * 5.f * Tuck, -6.f * Tuck));
    }
    else
    {
        FTransform Sill = Mix(BoardingDoor, BoardingSeat, .49f);
        Sill.AddToTranslation(FVector(-4.f, DoorSide * 8.f, -11.f));
        Root = SeatPhase < .5f ? Mix(BoardingDoor, Sill, Ramp(SeatPhase, 0.f, .5f)) :
            Mix(Sill, BoardingSeat, Ramp(SeatPhase, .5f, 1.f));
    }
    if (const double RunPace = GCalimaPace.Size2D(); Steps && BoardingPhase == EBoardingPhase::Enter && RunPace > 60.)
    {
        // Out of a run his body carries on over the shoes and comes to rest within the two steps; it does not stand still from one picture to the next.
        // The shorter the way, the harder he brakes, so that he does not run past the mark.
        const double RunClock = IntoSeat * BoardingDuration, RunBrake = FMath::Clamp((10. + .5 * ApproachLength) * 2.5 / RunPace, .16, double(ApproachFraction * BoardingDuration));
        Root.AddToTranslation(GCalimaPace * (RunClock * FMath::Square(FMath::Max(0., 1. - RunClock / RunBrake))));
    }
    Rider->SetRelativeTransform(Root);
    const bool bEntryOnLeft = DoorSide < 0.f;
    const float FarLeg = Lift ? Ramp(SeatPhase,.145f,.57f) : Low ? Ramp(SeatPhase, .10f, .58f) : Ramp(SeatPhase, .01f, .62f);
    const float NearLeg = Lift ? Ramp(SeatPhase,.35f,.765f) : Low ? Ramp(SeatPhase, .33f, .79f) : Ramp(SeatPhase, .35f, .95f);
    const float FarArm = Lift ? Ramp(SeatPhase,.19f,.61f) : Low ? Ramp(SeatPhase, .06f, .55f) : Ramp(SeatPhase, .18f, .83f);
    const float NearArm = Lift ? Ramp(SeatPhase,.22f,.71f) : Low ? Ramp(SeatPhase, .14f, .62f) : Ramp(SeatPhase, .27f, .99f);
    const float Weights[] = {Lift ? Ramp(SeatPhase,.17f,.67f) : Low ? Ramp(SeatPhase, .07f, .66f) : Ramp(SeatPhase, .05f, .96f), bEntryOnLeft ? NearLeg : FarLeg, bEntryOnLeft ? FarLeg : NearLeg,
        bEntryOnLeft ? NearArm : FarArm, bEntryOnLeft ? FarArm : NearArm};
    for (int32 Index = 0; Index < StandingBones.Num(); ++Index)
        Rider->BoneSpaceTransforms[Index].Blend(StandingBones[Index], SeatedBones[Index], Weights[BoardingLimbs[Index]]);
    Rider->MarkRefreshTransformDirty();
    Rider->RefreshBoneTransforms();

    const auto Twist = [this](FName Bone, FVector Axis, float Degrees)
    {
        FTransform T = Rider->GetBoneTransformByName(Bone, EBoneSpaces::ComponentSpace);
        T.SetRotation(FQuat(Axis, FMath::DegreesToRadians(Degrees)) * T.GetRotation());
        Rider->SetBoneTransformByName(Bone, T, EBoneSpaces::ComponentSpace);
    };
    if (!Steps && !bDrop && Approach > 0.f && Approach < 1.f && ApproachLength > 15.f)
    {
        const float Swing = FMath::Sin(Approach * ApproachLength * PI / 55.f) * FMath::Sin(Approach * PI);
        Twist(TEXT("thigh_l"), FVector::XAxisVector, Swing * 20.f);
        Twist(TEXT("thigh_r"), FVector::XAxisVector, -Swing * 20.f);
        Twist(TEXT("calf_l"), FVector::XAxisVector, -FMath::Max(0.f, Swing) * 22.f);
        Twist(TEXT("calf_r"), FVector::XAxisVector, -FMath::Max(0.f, -Swing) * 22.f);
    }
    if (const auto* Place = FindSeat(ModelId); Low && !Lift && Place && Place->LeftFoot.Z > Place->Pelvis.Z)
    {
        // His feet end up ahead of him under the dash and higher than his hips. Until he is low enough the knees come up and the feet stay back,
        // or the toes go through the dash; the thighs come up with them so that the shoes do not go down through the floor instead.
        const float Tuck = Ramp(SeatPhase, .35f, .55f) * (1.f - Ramp(SeatPhase, .7f, .95f)), Fold = Tuck * (ModelId == TEXT("Scythe") ? 56.f : 40.f);
        for (const bool bLeft : {true, false})
        {
            Twist(bLeft ? TEXT("thigh_l") : TEXT("thigh_r"), FVector::XAxisVector, Tuck * 22.f);
            Twist(bLeft ? TEXT("calf_l") : TEXT("calf_r"), FVector::XAxisVector, -Fold);
        }
    }
    const float Duck = Lift ? Ramp(SeatPhase,.12f,.365f)*(1.f-Ramp(SeatPhase,.55f,.77f)) : Low ? Ramp(SeatPhase, .04f, .37f) * (1.f - Ramp(SeatPhase, .61f, .89f)) : FMath::Sin(SeatPhase * PI);
    if (Duck > .001f)
    {
        Twist(TEXT("spine_01"), FVector::XAxisVector, -Duck * (Low ? 23.f : 15.f));
        if (Low) Twist(TEXT("neck_01"), FVector::XAxisVector, -Duck * 10.f);
    }
    const float OpenReach = (bDrop ? 1.f - Ramp(Travel, .0f, .34f) : Ramp(Approach, .42f, .96f)) * (1.f - Ramp(SeatPhase, .04f, .55f));
    const float CloseReach = .80f * Ramp(SeatPhase, .48f, .68f) * (1.f - Ramp(SeatPhase, .81f, .98f));
    // The Scythe has a narrow cutout and a powered latch. Keep the hand
    // on the wheel as the panel comes home, clear of the outside skin.
    const bool PowerLatch = Low && (ModelId == TEXT("Scythe") || ActorHasTag(TEXT("PalmEV")));
    const float InnerPull = PowerLatch ? 0.f : .52f * Ramp(SeatPhase, .69f, .78f) * (1.f - Ramp(SeatPhase, .87f, .99f));
    const float Reach = Lift ? 0.f : Low ? FMath::Max(OpenReach * (1.f - Ramp(SeatPhase, .03f, .23f)), InnerPull) : FMath::Max(OpenReach, CloseReach);
    if (Reach > .001f)
    {
        const auto* Seat = FindSeat(ModelId);
        const FName Hand = bEntryOnLeft ? TEXT("hand_l") : TEXT("hand_r");
        const FVector HandNow = Root.TransformPosition(Rider->GetBoneTransformByName(Hand, EBoneSpaces::ComponentSpace).GetLocation());
        FVector Handle(Seat->Pelvis.X + 6.f, DoorSide * Dimensions.Y * .5f, Seat->Pelvis.Z + 37.f);
        if (Low)
        {
            Handle.Z = Dimensions.Z * .56f;
            Handle.X -= 13.f;
            if (SeatPhase > .5f) Handle.Y -= DoorSide * 15.f;
            if (ActorHasTag(TEXT("PalmEV")))
            {
                const bool bTruck = ModelId == TEXT("Cybertruck");
                Handle.X=bTruck ? -26. : ModelId==TEXT("SU7") ? -8. : -19.;
                Handle.Y=DoorSide*(bTruck ? 118. : 107.);
                Handle.Z=bTruck ? 114. : ModelId==TEXT("SU7") ? 77. : 78.;
            }
        }
        if (const auto* Door = bEntryOnLeft ? LeftDoor.Get() : RightDoor.Get())
        {
            const FVector Hinge = Door->GetRelativeLocation();
            const FRotator Swing(0, Door->GetRelativeRotation().Yaw - 180.f, 0);
            Handle = Hinge + Swing.RotateVector(Handle - Hinge);
        }
        PlaceLimb(Rider, bEntryOnLeft ? TEXT("upperarm_l") : TEXT("upperarm_r"), bEntryOnLeft ? TEXT("lowerarm_l") : TEXT("lowerarm_r"),
            Hand, FMath::Lerp(HandNow, Handle, Reach), FVector(-.5f, DoorSide, -.18f));
    }
    if (bDrop && SeatPhase > 0.f)
    {
        // Hold the inner foot up for the sill, letting it follow the
        // pelvis only once the heel is clear. Use the same motion in the
        // swept rehearsal above, including the motion of the open door.
        FTransform ReleasePose = BoardingDoor;
        ReleasePose.AddToTranslation(-UpInCar * (Release * (1.f - Ramp(SeatPhase, 0.f, .195f))));
        Twist(TEXT("spine_01"), FVector::XAxisVector, -9.f * FMath::Sin(Shoulder * PI));
        FPalmBoardNewB::Guest(*Rider, ReleasePose, StandingBones, BoardingSeat, SeatedBones, SeatPhase);
    }
    else if (bDrop && IntoSeat > 0.f)
    {
        const float Bend = Ramp(Travel, Contact - .15f, Contact + .085f)
            * (1.f - Ramp(Travel, Contact + .085f, 1.f));
        if (Bend > .001f)
        {
            FTransform Shoes[2];
            for (int32 I = 0; I < 2; ++I)
                Shoes[I] = Rider->GetBoneTransformByName(I ? TEXT("foot_r") : TEXT("foot_l"), EBoneSpaces::ComponentSpace) * Root;
            Root.AddToTranslation(ModelRoot->GetComponentTransform().InverseTransformVectorNoScale(FVector(0., 0., -15. * Bend)));
            Rider->SetRelativeTransform(Root);
            Twist(TEXT("spine_01"), FVector::XAxisVector, -15.f * Bend);
            for (int32 I = 0; I < 2; ++I)
            {
                const FName Shoe = I ? TEXT("foot_r") : TEXT("foot_l");
                PlaceLimb(Rider, I ? TEXT("thigh_r") : TEXT("thigh_l"), I ? TEXT("calf_r") : TEXT("calf_l"),
                    Shoe, Shoes[I].GetLocation(), Root.TransformVectorNoScale(FVector::YAxisVector));
                FTransform Ankle = Rider->GetBoneTransformByName(Shoe, EBoneSpaces::ComponentSpace);
                Ankle.SetRotation(Root.GetRotation().Inverse() * Shoes[I].GetRotation());
                Rider->SetBoneTransformByName(Shoe, Ankle, EBoneSpaces::ComponentSpace);
            }
        }
    }
    else if (Steps) CalimaTransfer::Shuffle(Rider.Get(),Root,BoardingStart,BoardingDoor,DoorSide,IntoSeat/ApproachFraction);
    else if (Lift)
    {
        const double Curb=BoardingDoor.GetLocation().Z-CalimaTransfer::Tread+
            CalimaTransfer::LowShoe(Rider->GetSkinnedAsset()->GetRefSkeleton(),StandingBones);
        CalimaTransfer::Pose(Rider.Get(),Root,DoorSide,SeatPhase,FMath::Abs(Curb)<45. ? Curb : 0.,ApproachLength<=80.f,
            BoardingPhase!=EBoardingPhase::Enter && CalimaTransfer::Leaving,BoardingDoor,StandingBones);     // else he came from the roof
    }
    const bool bSolano = Low && ModelId==TEXT("Meteora");
    if (bSolano) SolanoTransfer::Fit(Rider.Get(),Root,DoorSide,SeatPhase,BoardingDoor,StandingBones,BoardingSeat,SeatedBones);
    if (ActorHasTag(TEXT("PalmEV")) && CabinRow)
        PalmEVTransfer::Fit(Rider.Get(),Root,DoorSide,SeatPhase,BoardingDoor,StandingBones,BoardingSeat,SeatedBones,CabinRow->FloorZ,ModelId==TEXT("SU7"));
    Rider->RefreshBoneTransforms();
    if (Lift && GPalmBoardWalkTrace && !CalimaTransfer::Rehearses)
    {
        const auto* Panel = bEntryOnLeft ? LeftDoor.Get() : RightDoor.Get();
        if (Panel)
        {
            FString Marks;
            for (const TCHAR* Joint : {TEXT("pelvis"),TEXT("spine_03"),TEXT("neck_01"),TEXT("head"),
                TEXT("upperarm_l"),TEXT("lowerarm_l"),TEXT("hand_l"),TEXT("upperarm_r"),TEXT("lowerarm_r"),TEXT("hand_r"),
                TEXT("thigh_l"),TEXT("calf_l"),TEXT("foot_l"),TEXT("ball_l"),
                TEXT("thigh_r"),TEXT("calf_r"),TEXT("foot_r"),TEXT("ball_r")})
            {
                const FVector Point=Root.TransformPosition(Rider->GetBoneLocationByName(Joint,EBoneSpaces::ComponentSpace));
                Marks+=FString::Printf(TEXT(" %s=%.2f,%.2f,%.2f"),Joint,Point.X,Point.Y,Point.Z);
            }
            const FVector Pin=Panel->GetRelativeLocation();
            const FQuat Spin=Panel->GetRelativeRotation().Quaternion();
            UE_LOG(LogTemp,Display,TEXT("PALM_LIFT out=%d side=%.0f into=%.4f phase=%.4f open=%.4f base=%.3f,%.3f,%.3f rot=%.6f,%.6f,%.6f,%.6f%s"),
                int32(BoardingPhase==EBoardingPhase::Exit),DoorSide,IntoSeat,SeatPhase,Opening,
                Pin.X,Pin.Y,Pin.Z,Spin.X,Spin.Y,Spin.Z,Spin.W,*Marks);
        }
    }
    if (bSolano && GPalmBoardWalkTrace && !CalimaTransfer::Rehearses)
    {
        // Sample the visible rider and the moving panel in car space.
        // The hidden walking capsule stays at the interact point.
        const auto* Panel = bEntryOnLeft ? LeftDoor.Get() : RightDoor.Get();
        if (Panel)
        {
            const FTransform Leaf = Panel->GetRelativeTransform();
            const FVector Pin = Leaf.GetLocation();
            const FQuat Spin = Leaf.GetRotation();
            UE_LOG(LogTemp,Display,TEXT("PALM_SOLANO out=%d side=%.0f into=%.5f phase=%.5f open=%.5f base=%.4f,%.4f,%.4f rot=%.6f,%.6f,%.6f,%.6f"),
                int32(BoardingPhase==EBoardingPhase::Exit),DoorSide,IntoSeat,SeatPhase,Opening,
                Pin.X,Pin.Y,Pin.Z,Spin.X,Spin.Y,Spin.Z,Spin.W);
            if (GPalmBoardWalkTrace >= 2) TraceRiderPose(*Rider, Root, TEXT("PALM_SOLANO_SKIN"));
        }
    }
}

void APalmVehicle::PosePalmettoBoarding(float IntoSeat)
{
    const float ApproachTime = FMath::Clamp(IntoSeat / ApproachFraction, 0.f, 1.f);
    const float Approach = Ramp(ApproachTime, 0.f, 1.f);
    const float SeatPhase = FMath::Clamp((IntoSeat - ApproachFraction) / (1.f - ApproachFraction), 0.f, 1.f);
    SetDoorOpening(DoorSide, BoardingDoorFraction(IntoSeat));

    const float SeatY=BoardingSeat.GetLocation().Y;
    const float AcrossCabin=DoorSide*SeatY<0.f ? 2.f*SeatY : 0.f;
    const float Shuffle=Ramp(SeatPhase,.50f,.95f);
    FTransform Root = ApproachPose(Approach);
    if (SeatPhase > 0.f)
    {
        const float Across = Ramp(SeatPhase,.065f,.92f);
        Root = Mix(BoardingDoor,BoardingSeat,Across);
        FVector Origin = Root.GetLocation();
        Origin.Z = FMath::Lerp(BoardingDoor.GetLocation().Z,BoardingSeat.GetLocation().Z,Ramp(SeatPhase,.16f,.92f));
        Origin.X += 10.f * FMath::Sin(Across * PI);
        Origin.Y += AcrossCabin*(Shuffle-Across);
        Root.SetLocation(Origin);
    }
    Rider->SetRelativeTransform(Root);
    const bool bEntryOnLeft = DoorSide < 0.f;
    const float FarLeg = Ramp(SeatPhase, .01f, .62f), NearLeg = Ramp(SeatPhase, .35f, .95f);
    const float FarArm = Ramp(SeatPhase, .18f, .83f), NearArm = Ramp(SeatPhase, .27f, .99f);
    const float Weights[] = {Ramp(SeatPhase, .05f, .96f), bEntryOnLeft ? NearLeg : FarLeg, bEntryOnLeft ? FarLeg : NearLeg,
        bEntryOnLeft ? NearArm : FarArm, bEntryOnLeft ? FarArm : NearArm};
    const float Landing=BoardingPhase!=EBoardingPhase::Enter ? 1.f-Ramp(ApproachTime,.04f,.94f) : 0.f;

    USkeletalMeshComponent* Visible=Landing>.0001f ? Appearance(Driver) : nullptr;
    if (Visible && Visible->GetSkeletalMeshAsset()==Rider->GetSkinnedAsset())
    {
        const auto& Skeleton=Visible->GetSkeletalMeshAsset()->GetRefSkeleton();
        TArray<FTransform> ComponentPose;
        ComponentPose.SetNumUninitialized(StandingBones.Num());
        for (int32 Index=0;Index<StandingBones.Num();++Index)
        {
            ComponentPose[Index]=Visible->GetSocketTransform(Skeleton.GetBoneName(Index),RTS_Component);
            const int32 Parent=Skeleton.GetParentIndex(Index);
            const FTransform Local=Parent==INDEX_NONE ? ComponentPose[Index] : ComponentPose[Index].GetRelativeTransform(ComponentPose[Parent]);
            const FTransform Standing=Mix(StandingBones[Index],Local,Landing);
            Rider->BoneSpaceTransforms[Index].Blend(Standing,SeatedBones[Index],Weights[BoardingLimbs[Index]]);
        }
    }
    else
    {
        for (int32 Index=0;Index<StandingBones.Num();++Index)
            Rider->BoneSpaceTransforms[Index].Blend(StandingBones[Index],SeatedBones[Index],Weights[BoardingLimbs[Index]]);
    }
    Rider->MarkRefreshTransformDirty();
    Rider->RefreshBoneTransforms();

    const auto Twist = [this](FName Bone, FVector Axis, float Degrees)
    {
        FTransform T = Rider->GetBoneTransformByName(Bone, EBoneSpaces::ComponentSpace);
        T.SetRotation(FQuat(Axis, FMath::DegreesToRadians(Degrees)) * T.GetRotation());
        Rider->SetBoneTransformByName(Bone, T, EBoneSpaces::ComponentSpace);
    };
    const float FootWeight=Ramp(IntoSeat,0.f,ApproachFraction*.32f);
    const FVector BodyRight=Root.GetRotation().RotateVector(-FVector::XAxisVector).GetSafeNormal2D();
    const FVector BodyForward=FVector::CrossProduct(BodyRight,FVector::UpVector);
    FTransform Goals[2];
    float LowerBody=0.f;
    for (int32 Leg=0;Leg<2;++Leg)
    {
        const auto& Rig=BoardingLegs[Leg];
        const auto& Plants=FootPlants[Leg];
        check(Plants.Num()>=2);
        const int32 Count=Plants.Num()-1;
        const float Step=FMath::Min(ApproachTime*Count,float(Count));
        const int32 I=FMath::Min(FMath::FloorToInt(Step),Count-1);
        const float Swing=Ramp(Step-I,0.f,1.f);
        FTransform& Shoe=Goals[Leg];
        Shoe=Mix(Plants[I],Plants[I+1],Swing);
        const float Stride=FVector::Dist2D(Plants[I].GetLocation(),Plants[I+1].GetLocation());
        Shoe.AddToTranslation(FVector(0,0,FMath::Min(9.f,Stride*.15f)*FMath::Sin(Swing*PI)));
        const float OutsideSign=Leg==0 ? -1.f : 1.f;
        const bool bOutside=(Leg==0)==bEntryOnLeft;
        if (SeatPhase>0.f)
        {
            const float Transfer=bOutside ? Ramp(SeatPhase,.23f,.88f) : Ramp(SeatPhase,.035f,.68f);
            Shoe=Mix(Plants.Last(),SeatedFeet[Leg],Transfer);
            const float Arc=FMath::Sin(Transfer*PI);
            const float Lift=FMath::Clamp(float(SeatedFeet[Leg].GetLocation().Z)*.32f+18.f,18.f,36.f);
            Shoe.AddToTranslation(FVector(6.f*Arc,AcrossCabin*(Shuffle-Transfer),Lift*Arc));
        }
        const auto HipCS=Rider->GetBoneTransformByName(LegBones[Leg].Hip,EBoneSpaces::ComponentSpace);
        const FVector Hip=Root.TransformPosition(HipCS.GetLocation());
        FVector Point=Shoe.GetLocation();
        const FVector Out=BodyRight*OutsideSign;

        const float Splay=FVector::DotProduct(Point-Hip,Out);
        const float Envelope=Ramp(SeatPhase,0.f,.24f);
        Point+=Out*((FMath::Clamp(Splay,-3.f,31.f)-Splay)*Envelope);
        if (SeatPhase>0.f)
        {
            const FVector ToeOffset=Shoe.TransformVectorNoScale(Rig.AnkleToBall);
            const float BallShift=float(ToeOffset.Z)-Rig.RestToeZ;
            const float Depth=Rig.SoleDepth+FMath::Max(-1.3f*BallShift,.4f*BallShift);

            for (const float AlongShoe : {-.45f,.45f,1.45f})
            {
                const float Y=DoorSide*(Point.Y+ToeOffset.Y*AlongShoe);
                const float Interior=1.f-Ramp(Y,CabinRow->FloorEnd[0],CabinRow->FloorEnd[1]);
                const float Sill=Ramp(Y,CabinRow->SillIn[0],CabinRow->SillIn[1])*(1.f-Ramp(Y,CabinRow->SillOut[0],CabinRow->SillOut[1]));
                const float SurfaceZ=CabinRow->FloorZ*Interior+CabinRow->SillRise*Sill;
                if (SurfaceZ>0.f)
                    Point.Z=FMath::Max(Point.Z,double(SurfaceZ+Depth+.5f));
            }
        }
        Shoe.SetLocation(Point);

        const float Span=LegSpan(Rig.Femur,Rig.Shin,30.);
        const double R2=FVector::DistSquared2D(Hip,Point);
        const float Vertical=FMath::Sqrt(FMath::Max(0.,double(Span*Span)-R2));
        LowerBody=FMath::Max(LowerBody,float(Hip.Z-Point.Z)-Vertical);
    }

    Root.AddToTranslation(FVector(0,0,-FMath::Clamp(LowerBody,0.f,22.f)*FootWeight));
    Rider->SetRelativeTransform(Root);
    for (int32 Leg=0;Leg<2;++Leg)
    {
        const float Sign=Leg==0 ? -1.f : 1.f;
        const FVector KneeAim=(BodyForward+BodyRight*Sign*.16f).GetSafeNormal();
        const FVector SeatedAim=FRotator(0,Sign*7.f,0).Vector();
        const FVector Aim=FMath::Lerp(KneeAim,SeatedAim,Ramp(SeatPhase,.73f,.95f)).GetSafeNormal();
        PoseBoardingLeg(Leg,Goals[Leg],Aim,FootWeight);
    }
    const float Duck = FMath::Sin(SeatPhase * PI);
    if (Duck > .001f) Twist(TEXT("spine_01"), FVector::XAxisVector, -Duck * 15.f);
    const float OpenReach = Ramp(ApproachTime, .04f, .98f) * (1.f - Ramp(SeatPhase, .10f, .53f));
    const float CloseReach = .80f * Ramp(SeatPhase, .48f, .68f) * (1.f - Ramp(SeatPhase, .81f, .98f));
    const float Reach = FMath::Max(OpenReach, CloseReach);
    if (Reach > .001f)
    {
        const auto* Seat = FindSeat(ModelId);
        const FName Hand = bEntryOnLeft ? TEXT("hand_l") : TEXT("hand_r");
        FVector Handle(Seat->Pelvis.X + 6.f, DoorSide * Dimensions.Y * .5f, Seat->Pelvis.Z + 37.f);
        if (const auto* Door = bEntryOnLeft ? LeftDoor.Get() : RightDoor.Get())
        {
            const FVector Hinge = Door->GetRelativeLocation();
            const FRotator Swing(0, Door->GetRelativeRotation().Yaw - 180.f, 0);
            Handle = Hinge + Swing.RotateVector(Handle - Hinge);
        }
        const FName Upper = bEntryOnLeft ? TEXT("upperarm_l") : TEXT("upperarm_r");
        const FName Lower = bEntryOnLeft ? TEXT("lowerarm_l") : TEXT("lowerarm_r");
        const auto At = [&](FName Name)
        {
            return Root.TransformPosition(Rider->GetBoneTransformByName(Name,EBoneSpaces::ComponentSpace).GetLocation());
        };
        const FVector Shoulder = At(Upper), Elbow = At(Lower), HandNow = At(Hand);
        const float Length = float(FVector::Distance(Shoulder,Elbow)+FVector::Distance(Elbow,HandNow));
        const FVector ToHandle = Handle-Shoulder;
        const FVector Reachable = Shoulder+ToHandle.GetClampedToMaxSize(FMath::Max(2.f,Length-3.f));
        const float InRange = 1.f - Ramp(float(ToHandle.Size()),Length+10.f,Length+68.f);
        PlaceLimb(Rider,Upper,Lower,Hand,Reachable,FVector(-.5f,DoorSide,-.18f),Reach * InRange);
    }
    Rider->RefreshBoneTransforms();
}

// How far on he is after a picture of Dt. A picture that took long does not move him a long way at once.
// What it leaves (Behind) he makes up in the next ones, a little faster than the clock, and it is never more than two pictures.
static float BoardingStep(float& Behind, float Dt)
{
    constexpr float AtOnce = .035f, MostBehind = .067f;
    if (Dt <= AtOnce && Behind <= 0.f) return Dt;
    const float Want = Dt + Behind;
    const float Step = Dt <= AtOnce ? FMath::Min(Want, FMath::Min(Dt * 1.25f, AtOnce)) : FMath::Max(AtOnce, Want - MostBehind);
    Behind = FMath::Max(0.f, Want - Step);
    return Step;
}

namespace
{
/** One solid piece of a car, for somebody who falls down in it or against it. */
struct FShellPiece
{
    FVector At = FVector::ZeroVector, Half = FVector::ZeroVector;       // in the car, or in the door it belongs to
    FQuat Turn = FQuat::Identity;
    int32 Of = 0;                                                       // the body; -1 the left door, 1 the right one
    bool bBears = false;                                                // something to lie on
};

// The car has a single box for all of it, and a limp limb goes through that. These are measured by how he sits in it: whatever the car, the floor is
// under his shoes, the seat under his thighs and behind his back, the dashboard before his hands and the roof over his head.
TArray<FShellPiece> CarShell(const FReferenceSkeleton& Ref, const TArray<FTransform>& Sat, const FTransform& Seat, const FVector& Size, const FBox& Left, const FBox& Right)
{
    const auto At = [&](const TCHAR* Bone) { return Seat.TransformPosition(CalimaTransfer::Held(Ref, Sat, Bone).GetLocation()); };
    const FVector Hip = At(TEXT("pelvis")), Neck = At(TEXT("neck_01")), Head = At(TEXT("head")), Hand = (At(TEXT("hand_l")) + At(TEXT("hand_r"))) * .5;
    const FVector Knee = (At(TEXT("calf_l")) + At(TEXT("calf_r"))) * .5, Foot = (At(TEXT("foot_l")) + At(TEXT("foot_r"))) * .5;
    const double L = Size.X * .5, W = Size.Y * .5, Floor = FMath::Max(Foot.Z - 9., 6.), Toe = Foot.X + 20., Waist = FMath::Max(Size.Z * .6, Hip.Z + 20.),
        Roof = FMath::Clamp(double(Size.Z) - 4., Head.Z + 19., Head.Z + 45.);
    TArray<FShellPiece> Out;
    const auto Add = [&Out](double X0, double X1, double Y0, double Y1, double Z0, double Z1, bool bBears = false)
    {
        if (X1 - X0 < 2. || Y1 - Y0 < 2. || Z1 - Z0 < 2.) return;
        FShellPiece& P = Out.AddDefaulted_GetRef();
        P.At = FVector(X0 + X1, Y0 + Y1, Z0 + Z1) * .5;
        P.Half = FVector(X1 - X0, Y1 - Y0, Z1 - Z0) * .5;
        P.bBears = bBears;
    };
    // A plate from one place to another, seen from the side.
    const auto Slant = [&Out](const FVector& A, const FVector& B, double Across, double Thick)
    {
        FShellPiece& P = Out.AddDefaulted_GetRef();
        P.At = (A + B) * .5;
        P.At.Y = 0.;
        P.Half = FVector(FVector2D(B.X - A.X, B.Z - A.Z).Size() * .5, Across, Thick * .5);
        P.Turn = FQuat(FVector::YAxisVector, -FMath::Atan2(B.Z - A.Z, B.X - A.X));
    };
    Add(-L + 20., L - 20., -W + 6., W - 6., 2., Floor, true);                                               // floor
    for (const double Side : {-1., 1.}) Add(Hip.X - 24., Knee.X - 14., Side * W * .43 - W * .37, Side * W * .43 + W * .37, Floor, Hip.Z - 10., true);          // seats
    for (const double Side : {-1., 1.})
    {
        Add(Hip.X - 34., Toe, Side * (W - 12.) - 10., Side * (W - 12.) + 10., 2., FMath::Max(Floor + 7., Size.Z * .23), true);                    // sills
        Add(-L + 40., Hip.X - 38., Side * (W - 20.) - 6., Side * (W - 20.) + 6., Waist, Roof - 4.);                                         // behind the doors
    }
    Add(Toe, L - 12., -W + 3., W - 3., -30., Waist);                                                        // nose; down into the street, or pushed over him the car would press him under it
    Add(-L + 12., Hip.X - 34., -W + 3., W - 3., -30., Waist);                                               // tail
    Add(Hand.X + 12., Toe + 4., -W + 14., W - 14., Knee.Z + 14., Hand.Z + 4.);                              // dashboard
    const FVector Up = (Neck - Hip).GetSafeNormal(), Behind = FVector(-Up.Z, 0., Up.X) * 19.;
    Slant(Hip + Behind - Up * 8., Head + Behind + Up * 10., W - 16., 8.);                                   // backs of the seats
    const FVector Edge(Head.X + 26., 0., Roof);
    Slant(FVector(Neck.X - 40., 0., Roof), Edge, W - 24., 4.);                                      // roof
    Slant(Edge, FVector(FMath::Max(Toe + 14., Edge.X + 20.), 0., Hand.Z + 4.), W - 24., 4.);                // windscreen
    for (const int32 Side : {-1, 1})
        if (const FBox& Door = Side < 0 ? Left : Right; Door.IsValid)
        {
            // The skin of a leaf runs through its hinge, on the inside of it he would lie. Shut it is turned by half a circle. Over the panel there is only glass.
            FShellPiece& P = Out.AddDefaulted_GetRef();
            const double Top = Door.Min.Z + (Door.Max.Z - Door.Min.Z) * .62;
            P.At = FVector((Door.Min.X + Door.Max.X) * .5, Side * 5., (Door.Min.Z + Top) * .5);
            P.Half = FVector(FMath::Max(1., (Door.Max.X - Door.Min.X) * .5), 5., FMath::Max(1., (Top - Door.Min.Z) * .5));
            P.Of = Side;
        }
    return Out;
}

// Getting in he brushes the seat, the pillar and the leaf more closely than a solid thing allows. Of each piece only that is left where he is not, or it would throw him out of itself.
// Bone tells where he is, in the car.
void ClearOfHim(TArray<FShellPiece>& Pieces, TFunctionRef<FVector(const TCHAR*)> Bone, const FTransform& Left, const FTransform& Right)
{
    struct FLimb { const TCHAR* From; const TCHAR* To; double Radius; };
    static const FLimb Limbs[] = {{TEXT("pelvis"), TEXT("spine_03"), 13.}, {TEXT("spine_03"), TEXT("spine_05"), 13.}, {TEXT("neck_01"), TEXT("head"), 8.}, {TEXT("head"), TEXT("head"), 12.}, {TEXT("upperarm_l"), TEXT("upperarm_r"), 8.},
        {TEXT("thigh_l"), TEXT("calf_l"), 8.}, {TEXT("calf_l"), TEXT("foot_l"), 6.}, {TEXT("foot_l"), TEXT("ball_l"), 5.}, {TEXT("upperarm_l"), TEXT("lowerarm_l"), 5.5}, {TEXT("lowerarm_l"), TEXT("hand_l"), 5.},
        {TEXT("thigh_r"), TEXT("calf_r"), 8.}, {TEXT("calf_r"), TEXT("foot_r"), 6.}, {TEXT("foot_r"), TEXT("ball_r"), 5.}, {TEXT("upperarm_r"), TEXT("lowerarm_r"), 5.5}, {TEXT("lowerarm_r"), TEXT("hand_r"), 5.}};
    for (int32 I = Pieces.Num() - 1; I >= 0; --I)
    {
        FShellPiece& P = Pieces[I];
        bool bLeft = true;
        for (const FLimb& Limb : Limbs)
            for (int32 Step = 0; bLeft && Step <= 6; ++Step)
            {
                FVector At = FMath::Lerp(Bone(Limb.From), Bone(Limb.To), Step / 6.);
                if (P.Of != 0) At = (P.Of < 0 ? Left : Right).InverseTransformPosition(At);
                const FVector In = P.Turn.UnrotateVector(At - P.At);
                // The one cut that takes least of it. What bears him is only let down, as a cushion is.
                int32 Axis = INDEX_NONE;
                double Side = 1., Least = 1.e9;
                for (int32 A = 0; A < 3; ++A)
                    for (const double S : {-1., 1.})
                    {
                        const double Deep = P.Half[A] - S * In[A] + Limb.Radius;        // from the face on that side to behind him
                        if (Deep <= 0.) { Least = -1.; continue; }
                        if (Least >= 0. && (!P.bBears || (A == 2 && S > 0.)) && Deep / P.Half[A] < Least) { Least = Deep / P.Half[A]; Axis = A; Side = S; }
                    }
                if (Least < 0. || Axis == INDEX_NONE) continue;
                const double Cut = Least * P.Half[Axis] * .5;
                FVector Off = FVector::ZeroVector;
                Off[Axis] = -Side * Cut;
                P.Half[Axis] -= Cut;
                P.At += P.Turn.RotateVector(Off);
                bLeft = P.Half[Axis] >= 1.;
            }
        if (!bLeft) Pieces.RemoveAt(I);
    }
}

// It stands where the car stands for as long as he lies there, and goes with the car if that is pushed (FPalmBoardNewB::WorldTick). Nothing but a limp body feels it.
AActor* LayShell(const USceneComponent& Model, const UStaticMeshComponent* Left, const UStaticMeshComponent* Right, const TArray<FShellPiece>& Pieces)
{
    FActorSpawnParameters Spawn;
    Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    Spawn.ObjectFlags |= RF_Transient;
    AActor* const Shell = Model.GetWorld() ? Model.GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Spawn) : nullptr;
    if (!Shell) return nullptr;
    for (const FShellPiece& P : Pieces)
    {
        const USceneComponent* const Of = P.Of == 0 ? &Model : P.Of < 0 ? static_cast<const USceneComponent*>(Left) : Right;
        if (!Of) continue;
        UBoxComponent* const Box = NewObject<UBoxComponent>(Shell);
        Box->SetMobility(EComponentMobility::Movable);
        Box->SetBoxExtent(P.Half);
        Box->SetCollisionObjectType(ECC_WorldStatic);
        Box->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
        Box->SetCollisionResponseToAllChannels(ECR_Ignore);
        Box->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
        Box->SetGenerateOverlapEvents(false);
        Box->SetCanEverAffectNavigation(false);
        if (!Shell->GetRootComponent()) Shell->SetRootComponent(Box);
        const FTransform There = FTransform(P.Turn, P.At) * FTransform(Of->GetComponentQuat(), Of->GetComponentLocation());
        Box->SetWorldLocationAndRotation(There.GetLocation(), There.GetRotation());
        Box->RegisterComponent();
    }
    Shell->SetLifeSpan(60.f);
    return Shell;
}
}

bool APalmVehicle::AdvanceBoarding(float Dt)
{
    if (GPalmBoardDie > 0.f && IsValid(Driver) && Kind == EPalmVehicleKind::Car && (IsBoarding() ? GetBoardingProgress() >= GPalmBoardDie : GPalmBoardDie >= 2.f && Controller))
    {
        GPalmBoardDie = 0.f;
        UGameplayStatics::ApplyDamage(Driver, 1.e6f, nullptr, nullptr, nullptr);
    }

    const TCHAR* RideEnded = nullptr;
    if (!IsBoarding())
    {
        if (GPalmRideEnd == 0 || !IsValid(Driver)) return false;
        AGulfCharacter* Seated = Cast<AGulfCharacter>(Driver);
        APlayerController* SeatPC = Cast<APlayerController>(Controller);
        if (!Seated || !SeatPC) return false;
        if (Seated->IsDead()) RideEnded = TEXT("dead");
        else if (Kind == EPalmVehicleKind::Car && FVector::DistSquared(Seated->GetActorLocation(), ModelRoot->GetComponentLocation()) > FMath::Square(1500.)) RideEnded = TEXT("respawn");
        if (!RideEnded) return false;
        const FVector Was = Seated->GetActorLocation();
        if (Kind != EPalmVehicleKind::Car)
        {

            const bool bOut = TryExit();
            if (bOut || GRideEndRefused.Get() != this)
                UE_LOG(LogTemp, Display, TEXT("PALM_RIDEEND id=%s kind=%d why=%s out=%d speed_kmh=%.1f hero=%.1f,%.1f,%.1f now=%.1f,%.1f,%.1f"), *ModelId, int32(Kind), RideEnded, bOut ? 1 : 0,
                    GetSpeedKmh(), Was.X, Was.Y, Was.Z, Seated->GetActorLocation().X, Seated->GetActorLocation().Y, Seated->GetActorLocation().Z);
            if (bOut)
            {
                GRideEndRefused.Reset();
                if (Seated->GetCharacterMovement()->MovementMode == MOVE_Walking) Seated->GetCharacterMovement()->DisableMovement();
                if (SeatPC->GetViewTarget() != Seated) SeatPC->SetViewTarget(Seated);
            }
            else GRideEndRefused = this;
            return false;
        }

        UE_LOG(LogTemp, Display, TEXT("PALM_RIDEEND id=%s kind=%d why=%s out=1 speed_kmh=%.1f hero=%.1f,%.1f,%.1f"), *ModelId, int32(Kind), RideEnded, GetSpeedKmh(), Was.X, Was.Y, Was.Z);
        Speed = VerticalSpeed = Throttle = Steering = 0.f;
        Road.ResetMotion();
        bool bOut = false;
        {
            const TGuardValue<bool> Forced(GExitForced, true);
            bOut = BeginCarExit(SeatPC);
        }
        if (!bOut)
        {

            ExitCapsule = Hull->GetComponentLocation() + FVector(0, 0, Hull->GetScaledBoxExtent().Z + Seated->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 30.f);
            BoardingController = SeatPC;
            BoardingPhase = EBoardingPhase::Exit;
            BoardingTime = 0.f;
        }
    }
    auto* PC = BoardingController.Get();
    if (!IsValid(Driver) || !IsValid(PC))
    {
        if (IsValid(Driver))
        {
            Driver->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
            Driver->SetActorLocation(ExitCapsule);
            Driver->SetActorTickEnabled(bDriverTickWasEnabled);
            Driver->SetActorHiddenInGame(false);
            Driver->SetActorEnableCollision(true);
            Driver->EnableInput(nullptr);
            Driver->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
        }
        if (Rider) { Rider->DestroyComponent(); Rider = nullptr; }
        BoardingPhase = EBoardingPhase::None;
        Driver = nullptr;
        return true;
    }

    if (GPalmBoardAbort != 0 || RideEnded)
    {
        const TCHAR* Ended = RideEnded;
        const AGulfCharacter* HeroNow = Cast<AGulfCharacter>(Driver);
        const bool bEnterNow = BoardingPhase == EBoardingPhase::Enter;
        if (Ended) {}
        else if (HeroNow && HeroNow->IsDead()) Ended = TEXT("dead");
        else if (GBoardHold.Car.Get() == this && GBoardHold.bEnter == bEnterNow)
        {
            if (bEnterNow) { if (!Driver->GetActorLocation().Equals(GBoardHold.At, 2.)) Ended = TEXT("respawn"); }
            else if (GBoardHold.bAttached && (Driver->GetAttachParentActor() != this || !Driver->GetRootComponent()->GetRelativeLocation().Equals(GBoardHold.At, 2.))) Ended = TEXT("respawn");
        }
        if (Ended)
        {
            ACharacter* Character = Driver;
            const bool bDead = HeroNow && HeroNow->IsDead();
            const FVector Was = Character->GetActorLocation();
            UE_LOG(LogTemp, Display, TEXT("PALM_BOARDABORT id=%s phase=%s why=%s t=%.3f into=%.3f hero=%.1f,%.1f,%.1f car=%.1f,%.1f,%.1f"), *ModelId,
                bEnterNow ? TEXT("enter") : BoardingPhase == EBoardingPhase::Exit ? TEXT("exit") : TEXT("return"), Ended, BoardingTime, GetBoardingProgress(),
                Was.X, Was.Y, Was.Z, GetActorLocation().X, GetActorLocation().Y, GetActorLocation().Z);

            // Dead on the way in or out he stays as he is: his own body takes over the pose of the figure and goes limp in it, the car bears him, and the door waits for him.
            TMap<FName, FTransform> Held;
            FTransform AsHeIs;
            const bool bAsHeIs = bDead && FPalmBoardNewB::Holds(*this, Held, AsHeIs);
            TArray<FShellPiece> Shell;
            if (bAsHeIs && SeatedBones.Num() == Rider->GetSkinnedAsset()->GetRefSkeleton().GetNum())
            {
                const auto Leaf = [](const UStaticMeshComponent* Door) { return Door && Door->GetStaticMesh() ? Door->GetStaticMesh()->GetBoundingBox() : FBox(ForceInit); };
                Shell = CarShell(Rider->GetSkinnedAsset()->GetRefSkeleton(), SeatedBones, BoardingSeat, Dimensions, Leaf(LeftDoor), Leaf(RightDoor));
                ClearOfHim(Shell, [this](const TCHAR* Name) { return Rider->GetRelativeTransform().TransformPosition(Rider->GetBoneLocationByName(Name, EBoneSpaces::ComponentSpace)); },
                    LeftDoor ? LeftDoor->GetRelativeTransform() : FTransform::Identity, RightDoor ? RightDoor->GetRelativeTransform() : FTransform::Identity);
            }

            FTransform Fell;
            bool bFell = false;
            if (!FPalmBoardNewB::BreaksOff(*this, bDead, Fell, bFell)) SetDoorOpening(DoorSide, 0.f);
            DoorPreOpen = 0.f;
            if (Rider) { Rider->DestroyComponent(); Rider = nullptr; }
            BoardingPhase = EBoardingPhase::None;
            Driver = nullptr;
            BoardingController.Reset();
            StandingBones.Reset();
            SeatedBones.Reset();
            BoardingLimbs.Reset();
            ApproachPoints.Reset();
            Speed = VerticalSpeed = Throttle = Steering = 0.f;
            bBrake = bDescend = false;
            Road.ResetMotion();
            SetEngine(false);
            SetActorTickEnabled(true);          // until it has come to rest (Tick)
            GExit = FExitAlwaysState();
            GBoardHold = FBoardHold();

            if (Character->GetAttachParentActor() == this)
            {
                Character->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
                if (bDead && !bEnterNow && !bAsHeIs) Character->SetActorLocation(ExitCapsule, false, nullptr, ETeleportType::TeleportPhysics);
            }
            if (bAsHeIs) Character->SetActorLocationAndRotation(AsHeIs.GetLocation(), AsHeIs.GetRotation(), false, nullptr, ETeleportType::TeleportPhysics);
            else if (bFell) Character->SetActorLocationAndRotation(Fell.GetLocation(), Fell.GetRotation(), false, nullptr, ETeleportType::TeleportPhysics);
            Character->SetActorTickEnabled(bDriverTickWasEnabled);
            Character->SetActorHiddenInGame(false);
            Character->SetActorEnableCollision(true);

            if (!(bDead && GPalmRideEnd != 0) && Character->GetCharacterMovement()->MovementMode == MOVE_None) Character->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
            if (PC->GetPawn() != Character) PC->Possess(Character);
            Character->EnableInput(PC);
            if (bAsHeIs) FPalmBoardNewB::Lends(*Character, Held);
            if (auto* Hero = Cast<AGulfCharacter>(Character)) Hero->OnVehicleExit();
            if (bAsHeIs && Character->GetMesh()->IsSimulatingPhysics()) FPalmBoardNewB::Waits(*this, *Character, LayShell(*ModelRoot, LeftDoor, RightDoor, Shell), Held.FindChecked(TEXT("pelvis")).GetLocation());
            else if (bAsHeIs)
            {
                // Nothing went limp there: beside the car, as before.
                if (bFell) Character->SetActorLocationAndRotation(Fell.GetLocation(), Fell.GetRotation(), false, nullptr, ETeleportType::TeleportPhysics);
                else if (!bEnterNow) Character->SetActorLocation(ExitCapsule, false, nullptr, ETeleportType::TeleportPhysics);
                if (auto* Hero = Cast<AGulfCharacter>(Character)) Hero->OnVehicleExit();
            }
            PC->SetViewTarget(Character);
            return true;
        }
    }
    float Took = FMath::Max(0.f, Dt);
    if (ModelId == TEXT("Calima"))
    {
        static TWeakObjectPtr<const APalmVehicle> Late;
        static float Behind = 0.f;
        if (Late.Get() != this || BoardingTime <= 0.f) { Late = this; Behind = 0.f; }
        Took = BoardingStep(Behind, Took);
        CalimaTransfer::Took = Took;
    }
    BoardingTime += Took;
    float Progress = GetBoardingProgress();

    // From wherever he is on the way out, the same way back into the seat.
    const auto SitBack = [&](const TCHAR* At, const TCHAR* Why, bool bWalkers)
    {
        BoardingPhase = EBoardingPhase::ReturnToSeat;
        BoardingTime = (1.f - FMath::Clamp(Progress, 0.f, 1.f)) * BoardingDuration;
        FExitSide Both[2];
        FExitSide& His = Both[DoorSide < 0.f ? 0 : 1];
        His.Why = Why;
        His.bWalkers = bWalkers;
        TellExitRefused(*this, *ModelId, At, ModelId==TEXT("Calima"), Both[0], Both[1], Driver, GExit.bHangs);
    };
    bool bExitAlways = BoardingPhase == EBoardingPhase::Exit && ExitAlwaysOn();
    FExitProbe Probe;
    if (bExitAlways)
    {
        if (GExit.Car.Get() != this)
        {
            GExit = FExitAlwaysState();
            GExit.Car = this;
            GExit.DoorPoint = ExitCapsule;
            GExit.Began = GetWorld()->GetTimeSeconds() - BoardingTime;
        }
        Probe.World = GetWorld();
        Probe.Car = this;
        Probe.Hero = Driver;
        Probe.Model = ModelRoot->GetComponentTransform();
        Probe.Body = FVector2D(Dimensions.X * .5, Dimensions.Y * .5);
        Probe.Hull = FVector2D(GetHullExtentOld().X, GetHullExtentOld().Y);
        Probe.Own = Hull->GetComponentTransform();
        Probe.Box = Hull->GetScaledBoxExtent();
        Probe.Radius = Driver->GetCapsuleComponent()->GetScaledCapsuleRadius();
        Probe.Half = Driver->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
        Probe.TopZ = float(Hull->GetComponentLocation().Z + Hull->GetScaledBoxExtent().Z);
        Probe.RoofZ = FMath::Max(Probe.TopZ, Probe.TopZ + 19.f + float(Dimensions.Z) - 2.f * GroundOffset - 3.f);
        if (const FSeat* SeatRow = FindSeat(ModelId)) Probe.RoofX = float(SeatRow->Pelvis.X) - 20.f;
        // Something has come to stand where he is about to step: back the way he came, never to another place.
        FExitProbe Slim = Probe;
        Slim.Radius -= 3.f;
        Slim.Half -= 4.f;
        int32 Walkers = 0, Solid = 0;
        const bool bEnds = Progress >= 1.f;
        if (bEnds || ModelId==TEXT("Calima")) ExitBlockers(Slim, ExitCapsule + FVector(0., 0., 4.), Walkers, Solid);
        if (Solid > 0 || (Walkers > 0 && BoardingTime > BoardingDuration + ExitWaits))
        {
            SitBack(bEnds ? TEXT("end") : TEXT("mid"), Solid > 0 ? TEXT("landing") : TEXT("walkers"), Solid == 0);
            Progress = GetBoardingProgress();
        }
        else if (bEnds && Walkers > 0) Progress = .9999f;       // he stands by the open door until they have made room
        if (BoardingPhase == EBoardingPhase::Exit && (GExit.Why == 1 || !DoorIsClear(Driver, ExitCapsule)))
        {
            if (AskWalkersAside(Probe, ExitCapsule, GExit.Steps) > 0)
            {
                ++GExit.Asked;
                if (GExit.Why == 0) GExit.Why = 1;
            }
        }
    }
    else if (BoardingPhase == EBoardingPhase::Exit && !DoorIsClear(Driver, ExitCapsule))
    {

        BoardingPhase = EBoardingPhase::ReturnToSeat;
        Progress = 1.f - Progress;
        BoardingTime = Progress * BoardingDuration;
    }
    bExitAlways &= BoardingPhase == EBoardingPhase::Exit;
    const bool Enter = BoardingPhase == EBoardingPhase::Enter;
    const bool Return = BoardingPhase == EBoardingPhase::ReturnToSeat;
    float IntoSeat = (Enter || Return) ? Progress : 1.f - Progress;
    if (Rider && BoardingPhase == EBoardingPhase::Exit) FPalmBoardNewB::Drawn(*this, *Rider);

    const bool bSolidExit = bExitAlways && GExit.Why == 2;
    if (bSolidExit && GExit.Where == 1 && !GExit.bFloorMoved)
    {

        FHitResult Top;
        const FVector At(ExitCapsule.X, ExitCapsule.Y, GExit.FloorZ);
        if (!GetWorld()->LineTraceSingleByChannel(Top, At + FVector(0, 0, 60), At - FVector(0, 0, 60), ECC_Pawn, ExitSolidQuery(Probe)) || Top.bStartPenetrating
            || FMath::Abs(float(Top.ImpactPoint.Z) - GExit.FloorZ) > 1.5f || Top.GetComponent() != GExit.Floor.Get())
        {
            GExit.bFloorMoved = true;
            UE_LOG(LogTemp, Display, TEXT("PALM_EXITPLAN2 id=%s where=rubble moved=1 t=%.3f"), *ModelId, BoardingTime);
        }
    }
    float Blend = -1.f;
    if (bSolidExit && GExit.CutInto >= 0.f)
    {
        GExit.BlendTime += FMath::Max(0.f, Dt);
        Blend = GExit.BlendSeconds > 1.e-3f ? FMath::Clamp(GExit.BlendTime / GExit.BlendSeconds, 0.f, 1.f) : 1.f;
        IntoSeat = (GExit.Slide == 3 ? GExit.StepInto : GExit.CutInto) * (1.f - Blend);
        Progress = Blend;
    }
    if (!bPlayedDoorOpen && !FPalmBoardNewB::HearsDoor(*this) && ((!PackRow && LowCockpit(ModelId)) ? BoardingDoorFraction(IntoSeat) : DoorAngleFraction(IntoSeat, ApproachFraction)) > (ModelId==TEXT("Calima") ? LiftPace(.035f) : .035f))
    {
        PlayCue(TEXT("car_door_open"), .65f);
        bPlayedDoorOpen = true;
    }

    const bool bOldWay = !FPalmBoardNewB::Pose(*this, IntoSeat);
    if (bOldWay) PoseBoarding(IntoSeat);
    if (Enter) FPalmBoardNewB::TookOver(*this);         // the first picture of the figure: one step on already
    if (bSolidExit)
    {
        // The coupe's exit ends on his shoes, a little under where the capsule would hold him.
        const FTransform Final = ModelId==TEXT("Calima") && GExit.Where==0 && !GExit.bFarPlace ? BoardingStart :
            (StandingOnActor * FTransform(FRotator(0, GetActorRotation().Yaw, 0), ExitCapsule)).GetRelativeTransform(Probe.Model);

        const auto LowerSole = [this]()
        {
            return float(FMath::Min(Rider->GetBoneLocationByName(TEXT("ball_l"), EBoneSpaces::ComponentSpace).Z, Rider->GetBoneLocationByName(TEXT("ball_r"), EBoneSpaces::ComponentSpace).Z));
        };
        const auto StepAtPlace = [this, &Final, &LowerSole](float DoorLeft)
        {
            FTransform Root = Final;
            Root.AddToTranslation(Final.TransformVectorNoScale(FVector(0., 0., FMath::Clamp(GExit.SoleRest - LowerSole(), -45.f, 45.f))));
            Rider->SetRelativeTransform(Root);
            SetDoorOpening(DoorSide, GExit.DoorAtCut * DoorLeft);
        };
        if (Blend >= 0.f && GExit.Slide == 1 && GExit.Way.Num() >= 2 && GExit.WayLength > 1.f)
        {

            FTransform Root = Mix(GExit.CutRoot, Final, Ramp(Blend, 0.f, 1.f));
            float Left = Ramp(Blend, 0.f, 1.f) * GExit.WayLength;
            FVector At = GExit.Way.Last();
            for (int32 I = 1; I < GExit.Way.Num(); ++I)
            {
                const float Leg = float(FVector::Dist(GExit.Way[I - 1], GExit.Way[I]));
                if (Left <= Leg)
                {
                    At = FMath::Lerp(GExit.Way[I - 1], GExit.Way[I], Leg > .01f ? double(Left / Leg) : 1.);
                    break;
                }
                Left -= Leg;
            }
            Root.SetLocation(At);
            Rider->SetRelativeTransform(Root);
        }
        else if (Blend >= 0.f && GExit.Slide == 3) StepAtPlace(1.f - Blend);
        else if (Blend >= 0.f) Rider->SetRelativeTransform(Mix(GExit.CutRoot, Final, Ramp(Blend, 0.f, 1.f)));
        else
        {

            const FTransform Root = Rider->GetRelativeTransform();
            FVector Trunk = (StandingOnActor.Inverse() * Root * Probe.Model).GetLocation();

            Trunk.Z = (GExit.Where != 0 ? GExit.DoorPoint.Z : ExitCapsule.Z) + 5.f;
            bool bBodyInside = false;
            if (ModelId==TEXT("Calima"))
            {
                // He bends and turns round what the capsule would touch, and that has been looked at before he left the seat. Here only what has come since.
                TArray<FExitMark> Marks;
                MarkBody(*Rider, Probe.Model, Marks);
                for (const FExitMark& One : Marks)
                    bBodyInside = bBodyInside || (!One.bLow && FMath::Abs(Probe.Model.InverseTransformPosition(One.At).Y) > Probe.Body.Y
                        && GetWorld()->OverlapBlockingTestByChannel(One.At, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(One.Radius * .7f), ExitSolidQuery(Probe)));
            }
            else bBodyInside = !GExit.bHangs && GetWorld()->OverlapBlockingTestByChannel(Trunk, FQuat::Identity, ECC_Pawn,
                FCollisionShape::MakeCapsule(Probe.Radius * .85f, Probe.Half - 4.f), ExitSolidQuery(Probe));

            const bool bInside = bBodyInside || (GExit.DoorMax < 1.f && BoardingDoorFraction(IntoSeat) > GExit.DoorMax + .02f);
            if (bInside)
            {
                SitBack(TEXT("mid"), TEXT("path"), false);
                return true;
            }
            if (!bInside)
            {
                GExit.FreeInto = IntoSeat;
                GExit.FreeRoot = Root;
                GExit.bHaveFree = true;
            }
            if (bInside || Progress >= 1.f)
            {
                GExit.CutInto = GExit.bHaveFree ? GExit.FreeInto : 1.f;
                GExit.CutRoot = GExit.bHaveFree ? GExit.FreeRoot : BoardingSeat;
                if (bInside) PoseBoarding(GExit.CutInto);
                const float Way = float(FVector::Dist(GExit.CutRoot.GetLocation(), Final.GetLocation()));
                GExit.BlendSeconds = Way < 3.f ? 0.f : FMath::Clamp(Way / 600.f, .18f, .40f);
                if (GExit.Where >= 2) GExit.BlendSeconds = .40f;

                const int32 Slide = FMath::Clamp(GPalmExitSlide, 0, 3);
                if (Slide != 0 && GExit.bFarPlace && Way >= 3.f && (GExit.Where >= 2
                    || CrossesBody(FVector2D(GExit.CutRoot.GetLocation()), FVector2D(Final.GetLocation()), FVector2D(Probe.Body.X + Probe.Radius * .5f, Probe.Body.Y + Probe.Radius * .5f))))
                {
                    GExit.Slide = Slide;
                    GExit.DoorAtCut = FMath::Min(BoardingDoorFraction(GExit.CutInto), GExit.DoorMax);
                    if (Slide == 1)
                    {
                        GExit.WayLength = ExitWayRound(GExit.CutRoot.GetLocation(), Final.GetLocation(), FVector2D(Probe.Body.X + Probe.Radius, Probe.Body.Y + Probe.Radius),
                            DoorSide, GExit.Where >= 2, GExit.Way);
                        GExit.BlendSeconds = FMath::Clamp(GExit.WayLength / 450.f, .25f, .80f);
                    }
                    else if (Slide == 2) GExit.BlendSeconds = 0.f;
                    else
                    {

                        const float HalfOut = ApproachFraction + (1.f - ApproachFraction) * .5f;
                        GExit.StepInto = FMath::Min(GExit.CutInto, HalfOut);
                        GExit.BlendSeconds = .36f * GExit.StepInto / HalfOut;
                        if (GExit.BlendSeconds < .05f) GExit.BlendSeconds = 0.f;
                        else
                        {
                            PoseBoarding(0.f);
                            GExit.SoleRest = LowerSole();
                            PoseBoarding(GExit.StepInto);
                            StepAtPlace(1.f);
                        }
                    }
                    UE_LOG(LogTemp, Display, TEXT("PALM_EXITSLIDE id=%s mode=%d where=%s way_cm=%.0f seconds=%.3f cut=%.3f door=%.2f door_max=%.1f points=%d step=%.3f t=%.3f"), *ModelId, Slide,
                        ExitWhereName(GExit.Where), Slide == 1 ? GExit.WayLength : Way, GExit.BlendSeconds, GExit.CutInto, GExit.DoorAtCut, GExit.DoorMax, GExit.Way.Num(), GExit.StepInto, BoardingTime);
                }
                GExit.BlendTime = 0.f;
                Progress = GExit.BlendSeconds > 0.f ? 0.f : 1.f;
            }
        }
        if (GExit.DoorMax < 1.f)
        {

            const auto* Leaf = DoorSide < 0.f ? LeftDoor.Get() : RightDoor.Get();
            if (Leaf && FMath::Abs(FRotator::NormalizeAxis(Leaf->GetRelativeRotation().Yaw - 180.f)) > 66.f * GExit.DoorMax + .01f) SetDoorOpening(DoorSide, GExit.DoorMax);
        }
    }
    // The coupe has a head path of its own, measured under its roof rail.
    if (bOldWay && BoardingPhase == EBoardingPhase::Exit && GExit.Where == 0 && ModelId!=TEXT("Calima")) FPalmBoardNewB::Stoop(*this);
    if (bOldWay && !HasBoardingLegs() && ModelId != TEXT("Calima"))
    {
        FCollisionQueryParams Underfoot(SCENE_QUERY_STAT(PalmBoardSoles), false, this);
        Underfoot.AddIgnoredActor(Driver);
        KeepSolesUp(Rider, ModelRoot->GetComponentTransform().TransformPosition(BoardingDoor.GetLocation()).Z - 4., Ramp(IntoSeat, 0.f, .08f) * (1.f - Ramp(IntoSeat, .86f, .98f)), Underfoot);
    }
    // Sample the rendered skeleton after the final door cap, ground
    // correction and head clearance. The walking pawn stays at the point
    // of interaction while the rider moves and cannot stand in for it.
    if (GPalmBoardWalkTrace && Rider && ModelRoot && Driver)
    {
        const auto* Panel = DoorSide < 0.f ? LeftDoor.Get() : RightDoor.Get();
        if (Panel)
        {
            FString Marks;
            Marks.Reserve(730);
            const FTransform Frame = ModelRoot->GetComponentTransform();
            const FTransform DrawnInCar = Rider->GetComponentTransform().GetRelativeTransform(Frame);
            const FTransform Door = Panel->GetComponentTransform().GetRelativeTransform(Frame);
            const FVector Pin = Door.GetLocation();
            const FQuat Spin = Door.GetRotation();
            for (const TCHAR* Name : {TEXT("pelvis"),TEXT("spine_03"),TEXT("neck_01"),TEXT("head"),
                TEXT("upperarm_l"),TEXT("lowerarm_l"),TEXT("hand_l"),TEXT("upperarm_r"),TEXT("lowerarm_r"),TEXT("hand_r"),
                TEXT("thigh_l"),TEXT("calf_l"),TEXT("foot_l"),TEXT("ball_l"),
                TEXT("thigh_r"),TEXT("calf_r"),TEXT("foot_r"),TEXT("ball_r")})
            {
                const FVector At = DrawnInCar.TransformPosition(Rider->GetBoneLocationByName(Name, EBoneSpaces::ComponentSpace));
                Marks += FString::Printf(TEXT(" %s=%.2f,%.2f,%.2f"),Name,At.X,At.Y,At.Z);
            }
            UE_LOG(LogTemp, Display, TEXT("PALM_RIDER_FRAME id=%s out=%d back=%d side=%.0f t=%.4f into=%.5f draw=%d hidden=%d collision=%d base=%.3f,%.3f,%.3f rot=%.6f,%.6f,%.6f,%.6f%s"),
                *ModelId, int32(!Enter && !Return), int32(Return), DoorSide, BoardingTime, IntoSeat,
                int32(Rider->IsVisible()), int32(Driver->IsHidden()), int32(Driver->GetActorEnableCollision()),
                Pin.X,Pin.Y,Pin.Z,Spin.X,Spin.Y,Spin.Z,Spin.W,*Marks);
            if (GPalmBoardWalkTrace >= 2 && (PackRow || ModelId == TEXT("Meteora") || ActorHasTag(TEXT("PalmEV"))))
            {
                TraceRiderPose(*Rider, DrawnInCar, TEXT("PALM_RIDER_SKIN"));
                if (GPalmBoardWalkTrace >= 3) TraceRiderSkin(*Rider, DrawnInCar);
                // Sample the surface under each shoe in model space. On a
                // bank the two feet need not be over the same height.
                FCollisionQueryParams Under(SCENE_QUERY_STAT(PalmRiderSurface), false, this);
                Under.AddIgnoredActor(Driver);
                Marks.Reset();
                for (const TCHAR* Name : {TEXT("foot_l"),TEXT("ball_l"),TEXT("foot_r"),TEXT("ball_r")})
                {
                    const FVector At = Rider->GetBoneLocationByName(Name, EBoneSpaces::WorldSpace);
                    FHitResult FloorHit;
                    if (GetWorld()->LineTraceSingleByChannel(FloorHit, At + FVector(0.,0.,28.),
                        At - FVector(0.,0.,215.), ECC_Pawn, Under) && FloorHit.ImpactNormal.Z > .5f && !FloorHit.bStartPenetrating)
                    {
                        const FVector Ground = Frame.InverseTransformPosition(FloorHit.ImpactPoint);
                        const FVector Normal = Frame.InverseTransformVectorNoScale(FloorHit.ImpactNormal);
                        Marks += FString::Printf(TEXT(" %s=%.3f,%.3f,%.3f,%.5f,%.5f,%.5f"), Name,
                            Ground.X, Ground.Y, Ground.Z, Normal.X, Normal.Y, Normal.Z);
                    }
                    else Marks += FString::Printf(TEXT(" %s=miss"), Name);
                }
                UE_LOG(LogTemp,Display,TEXT("PALM_RIDER_FLOOR%s"),*Marks);
            }
        }
    }
    if (GPalmBoardWalkTrace && !Enter && GExit.bHangs && PackRow && Rider)
    {
        const FTransform At = Rider->GetRelativeTransform();
        const auto Point = [&](const TCHAR* Key) { return At.TransformPosition(Rider->GetBoneLocationByName(Key, EBoneSpaces::ComponentSpace)); };
        const FVector Pelvis = Point(TEXT("pelvis")), Foot = Point(DoorSide > 0 ? TEXT("foot_r") : TEXT("foot_l"));
        const auto* Panel = DoorSide < 0.f ? LeftDoor.Get() : RightDoor.Get();
        const FVector Edge = Panel ? Panel->GetRelativeTransform().InverseTransformPosition(Pelvis) : FVector::ZeroVector;
        if (GPalmBoardWalkTrace > 1)
        {
            const FTransform HullPose = ModelRoot->GetComponentTransform();
            const FVector H = HullPose.TransformPosition(Pelvis);
            const FVector A = HullPose.TransformPosition(Point(TEXT("foot_l")));
            const FVector B = HullPose.TransformPosition(Point(TEXT("foot_r")));
            UE_LOG(LogTemp, Display, TEXT("PALM_DROP_WORLD t=%.3f h=%.1f left=%.1f right=%.1f"),
                BoardingTime, H.Z, A.Z, B.Z);
        }
        UE_LOG(LogTemp, Display, TEXT("PALM_DROP_TRACE t=%.3f phase=%.3f hip=%.1f,%.1f,%.1f shoe=%.1f,%.1f,%.1f panel=%.1f,%.1f,%.1f"),
            BoardingTime, IntoSeat, Pelvis.X, Pelvis.Y, Pelvis.Z, Foot.X, Foot.Y, Foot.Z, Edge.X, Edge.Y, Edge.Z);
    }
    if (GPalmBoardWalkTrace != 0 && Enter)
    {

        const float Gap = LeafGap(Driver->GetActorLocation(), DoorSide, Driver->GetCapsuleComponent()->GetScaledCapsuleRadius());
        SequenceMinLeaf = BoardingTime <= Dt + 1.e-4f ? Gap : FMath::Min(SequenceMinLeaf, Gap);
        const FVector Figure = Rider->GetRelativeLocation();

        const FVector LB = Rider->GetBoneLocationByName(TEXT("ball_l"), EBoneSpaces::WorldSpace), RB = Rider->GetBoneLocationByName(TEXT("ball_r"), EBoneSpaces::WorldSpace);
        UE_LOG(LogTemp, Display, TEXT("PALM_BW SEQ id=%s t=%.3f into=%.4f door=%.2f leafgap=%.1f figure=%.1f,%.1f,%.1f ball_l=%.2f,%.2f,%.2f ball_r=%.2f,%.2f,%.2f"), *ModelId, BoardingTime, IntoSeat,
            BoardingDoorFraction(IntoSeat) * 66.f, Gap, Figure.X, Figure.Y, Figure.Z, LB.X, LB.Y, LB.Z, RB.X, RB.Y, RB.Z);
    }

    const float SideView = -DoorSide * (Enter ? PalmBoardViewDeg(this) : 54.f);

    const float WantYaw = (Enter || Return) ? FMath::Lerp(SideView, 0.f, Ramp(Progress, .65f, 1.f)) : (bSolidExit && GExit.bFarPlace) ? ViewYaw : SideView;
    ViewYaw = FMath::FInterpTo(ViewYaw, WantYaw, Dt, 7.f);
    Boom->SetRelativeRotation(FRotator(ViewPitch, ViewYaw, 0));
    if (Progress < 1.f) return true;

    BoardingPhase = EBoardingPhase::None;
    if (GPalmBoardWalkTrace != 0 && Enter)
        UE_LOG(LogTemp, Display, TEXT("PALM_BW SEATED id=%s side=%.0f sequence=%.3f preopen=%.2f leafgap_min=%.1f"), *ModelId, DoorSide, BoardingDuration, DoorPreOpen, SequenceMinLeaf);
    DoorPreOpen = 0.f;
    if (Return)
    {
        PlayCue(TEXT("car_door_close"));
        ExitUnlockTime = GetWorld()->GetTimeSeconds() + .22f;
        return true;
    }
    if (Enter)
    {
        Driver->AttachToComponent(ModelRoot, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
        PC->Possess(this);
        PC->SetViewTarget(this);
        ExitUnlockTime = GetWorld()->GetTimeSeconds() + .26f;
        if (!FPalmBoardNewB::ShutIn(*this)) PlayCue(TEXT("car_door_close"));
        if (!ActorHasTag(TEXT("PalmEV"))) PlayCue(TEXT("car_start"), .45f);
        SetEngine(true);
    }
    else
    {
        ACharacter* Character = Driver;
        bool bHoldView = false;
        if (bExitAlways)
        {

            if (GExit.Why != 0 && GPalmExitAlways >= 2)
            {
                UE_LOG(LogTemp, Display, TEXT("PALM_EXIT why=%s side=%s moved_cm=%d id=%s t=%.3f asked=%d cut=%.3f blend=%.3f place=%.1f,%.1f,%.1f door=%.1f,%.1f,%.1f where=%s"),
                    GExit.Why == 1 ? TEXT("walkers") : TEXT("solid"), DoorSide < 0.f ? TEXT("L") : TEXT("R"), FMath::RoundToInt32(float(FVector::Dist2D(GExit.DoorPoint, ExitCapsule))),
                    *ModelId, GetWorld()->GetTimeSeconds() - GExit.Began, GExit.Asked, GExit.CutInto, GExit.BlendSeconds, ExitCapsule.X, ExitCapsule.Y, ExitCapsule.Z,
                    GExit.DoorPoint.X, GExit.DoorPoint.Y, GExit.DoorPoint.Z, ExitWhereName(GExit.Where));
            }
            else if (GExit.Why != 0)
            {
                UE_LOG(LogTemp, Display, TEXT("PALM_EXIT why=%s side=%s moved_cm=%d id=%s t=%.3f asked=%d cut=%.3f blend=%.3f place=%.1f,%.1f,%.1f door=%.1f,%.1f,%.1f"),
                    GExit.Why == 1 ? TEXT("walkers") : TEXT("solid"), DoorSide < 0.f ? TEXT("L") : TEXT("R"), FMath::RoundToInt32(float(FVector::Dist2D(GExit.DoorPoint, ExitCapsule))),
                    *ModelId, GetWorld()->GetTimeSeconds() - GExit.Began, GExit.Asked, GExit.CutInto, GExit.BlendSeconds, ExitCapsule.X, ExitCapsule.Y, ExitCapsule.Z,
                    GExit.DoorPoint.X, GExit.DoorPoint.Y, GExit.DoorPoint.Z);
            }
            if (GExit.Slide >= 2) SetDoorOpening(DoorSide, 0.f);
            bHoldView = GExit.bFarPlace && GPalmExitSlide != 0;
            GExit = FExitAlwaysState();
        }
        Character->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
        Character->SetActorLocationAndRotation(ExitCapsule, FRotator(0, GetActorRotation().Yaw, 0), false, nullptr, ETeleportType::TeleportPhysics);
        Character->SetActorTickEnabled(bDriverTickWasEnabled);
        Character->SetActorHiddenInGame(false);
        Character->SetActorEnableCollision(true);
        Character->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
        PC->Possess(Character);
        Character->EnableInput(PC);
        PC->SetControlRotation(FRotator(-9.f, GetActorRotation().Yaw, 0));
        if (auto* Hero = Cast<AGulfCharacter>(Character)) Hero->OnVehicleExit();
        FPalmBoardNewB::HandOver(*this, *Character);
        PC->SetViewTarget(this);

        if (bHoldView) PC->SetViewTargetWithBlend(Character, .22f, VTBlend_Linear, 0.f, true);
        else PC->SetViewTargetWithBlend(Character, .22f);
        Rider->DestroyComponent();
        Rider = nullptr;
        Driver = nullptr;
        BoardingController.Reset();
        StandingBones.Reset();
        SeatedBones.Reset();
        BoardingLimbs.Reset();
        ApproachPoints.Reset();
        Speed = VerticalSpeed = Throttle = Steering = 0.f;
        bBrake = bDescend = false;
        Road.ResetMotion();
        SetEngine(false);
        SetActorTickEnabled(true);          // until it has come to rest (Tick): stopped here, a car that still leaned would lean for good
        UE_LOG(LogTemp, Display, TEXT("PALM_DOOR left car=%s %s"), *ModelId, *StandsHow(ModelRoot->GetComponentTransform(), GetActorTransform(), GroundOffset, RoadWheels));
        if (!FPalmBoardNewB::ShutOut(*this)) PlayCue(TEXT("car_door_close"));
    }
    return true;
}

void APalmVehicle::EndPlay(const EEndPlayReason::Type Reason)
{
    if (Reason == EEndPlayReason::Destroyed && Kind == EPalmVehicleKind::Car && IsValid(Driver))
    {
        ACharacter* Character = Driver;
        Character->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
        // Between two rides that place is the one from the last ride, perhaps across the town.
        if (!IsBoarding() && Hull) ExitCapsule = Hull->GetComponentLocation() + FVector(0, 0, Hull->GetScaledBoxExtent().Z + Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 30.f);
        Character->SetActorLocation(ExitCapsule);
        Character->SetActorHiddenInGame(false);
        Character->SetActorEnableCollision(true);
        Character->SetActorTickEnabled(bDriverTickWasEnabled);
        Character->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
        if (auto* PC = BoardingController.Get())
        {
            PC->Possess(Character);
            PC->SetViewTarget(Character);
            Character->EnableInput(PC);
        }
    }
    Super::EndPlay(Reason);
}
