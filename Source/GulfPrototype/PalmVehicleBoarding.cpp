#include "PalmVehicle.h"
#include "PalmVehicleCabin.h"
#include "PalmVehicleBoardingNewB.h"
#include "PalmDriverFit.h"
#include "PalmGuest.h"
#include "GulfCharacter.h"
#include "PalmHotelLobby.h"
#include "PalmMotion.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "Engine/StaticMesh.h"
#include "HAL/IConsoleManager.h"

#include "PalmPed.h"
#include "Engine/OverlapResult.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/DelayedAutoRegister.h"
#include "Misc/Parse.h"
#include "TimerManager.h"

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
static FAutoConsoleVariableRef CVarPalmBoardWalkTrace(TEXT("palm.BoardWalk.Trace"), GPalmBoardWalkTrace, TEXT("1: log one line per tick of the walk to the door and of the boarding sequence (measurement only)."));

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
    return Id == TEXT("Scythe") || Id == TEXT("Meteora") || Id == TEXT("Vespera") || Id == TEXT("Calima");
}
// Reserve the raised panel's volume when choosing doors. A low awning
// over the left sill may still leave a usable way in through the right.
// The lower box starts above an ordinary kerb: the panel clears that.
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
    return Open({22.,Side*102.,202.},{125.,34.,70.}) && Open({-7.,Side*122.,78.},{95.,14.,58.});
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
#include "PalmCalimaTransfer.inl"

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

TWeakObjectPtr<UBoxComponent> GExitPlate;
TWeakObjectPtr<ACharacter> GExitPlateHero;
FTimerHandle GExitPlateTimer;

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
};

FCollisionQueryParams ExitSolidQuery(const FExitProbe& P)
{
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmExitSolid), false, P.Car);
    Query.AddIgnoredActor(P.Hero);
    for (TActorIterator<APalmPed> It(P.World); It; ++It) Query.AddIgnoredActor(*It);
    return Query;
}

template <typename TFloor>
bool FindExitPlace(const FExitProbe& P, TFloor&& Floor, float Side, const FVector2D& Door, FVector& OutPlace, float& OutMoved, int32& OutGroup)
{
    struct FCandidate { FVector2D At; double Way; int32 Group; };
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
        FVector Place = P.Model.TransformPosition(FVector(C.At.X, C.At.Y, 0));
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
    if (!HasBoardingLegs())
    {
        PlaceLimb(Rider,TEXT("thigh_l"),TEXT("calf_l"),TEXT("foot_l"),Anchors->LeftFoot,FVector(1,-Apart,.14));
        PlaceLimb(Rider,TEXT("thigh_r"),TEXT("calf_r"),TEXT("foot_r"),Anchors->RightFoot,FVector(1,Apart,.14));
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
    PlaceLimb(Sitting, TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"), bAtWheel ? Anchors->LeftFoot : Other(Anchors->RightFoot), FVector(1, -Apart, .14));
    PlaceLimb(Sitting, TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r"), bAtWheel ? Anchors->RightFoot : Other(Anchors->LeftFoot), FVector(1, Apart, .14));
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

bool APalmVehicle::SelectDoor(ACharacter* Character, float Preferred, FVector& OutCenter, float& OutSide) const
{
    const FSeat* Seat = FindSeat(ModelId);
    if (!Seat) return false;
    const auto* Capsule = Character->GetCapsuleComponent();
    for (float Side : {Preferred, -Preferred})
    {
        const float Width = Dimensions.Y * .5f + Capsule->GetScaledCapsuleRadius() + (ModelId==TEXT("Calima") ? 27.f : 18.f);

        const float DoorX=Seat->bHasStand ? Seat->StandX : Road.bPalmettoPrototype ? 21.f : float(Seat->Pelvis.X)-12.f;
        if (ModelId==TEXT("Calima") && !LiftRoom(*this,Character,ModelRoot->GetComponentTransform(),Side)) continue;
        FVector Point = ModelRoot->GetComponentTransform().TransformPosition(FVector(DoorX, Side * Width, 0));
        FHitResult Floor;
        if (!Surface(Point, Floor) || Floor.ImpactNormal.Z < .65f ||
            FMath::Abs(Floor.ImpactPoint.Z - Point.Z) > 75.f) continue;
        Point.Z = Floor.ImpactPoint.Z + Capsule->GetScaledCapsuleHalfHeight() + 4.f;
        if (!DoorIsClear(Character, Point))
        {
            // Down on the road the edge of a kerb reaches into his capsule. He stands on the kerb there.
            if (!FPalmBoardNewB::StepsOverKerb()) continue;
            double High = Floor.ImpactPoint.Z;
            for (int32 I = 0; I < 8; ++I)
            {
                const double Round = I * UE_DOUBLE_PI / 4.;
                FHitResult Edge;
                if (Surface(FVector(Floor.ImpactPoint) + FVector(FMath::Cos(Round), FMath::Sin(Round), 0.) * Capsule->GetScaledCapsuleRadius(), Edge) && Edge.ImpactNormal.Z >= .65f && Edge.ImpactPoint.Z - Floor.ImpactPoint.Z < 32.)
                    High = FMath::Max(High, double(Edge.ImpactPoint.Z));
            }
            Point.Z = High + Capsule->GetScaledCapsuleHalfHeight() + 4.f;
            if (High - Floor.ImpactPoint.Z < 3. || !DoorIsClear(Character, Point)) continue;
        }
        OutCenter = Point;
        OutSide = Side;
        return true;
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
    const FTransform Model = ModelRoot->GetComponentTransform();
    const FVector From = Model.InverseTransformPosition(Character->GetActorLocation());

    bool bFromTop = false;
    if (!SelectDoor(Character, From.Y > 0 ? 1.f : -1.f, ExitCapsule, DoorSide))
    {
        const FSeat* SeatRow = FindSeat(ModelId);
        const float Feet = float(Character->GetActorLocation().Z) - Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
        const float HullTop = float(Hull->GetComponentLocation().Z + Hull->GetScaledBoxExtent().Z);
        if (GPalmExitAlways < 2 || !SeatRow || FMath::Abs(From.X) > Dimensions.X * .5f || FMath::Abs(From.Y) > Dimensions.Y * .5f || Feet < HullTop - 12.f) return false;
        DoorSide = SeatRow->Pelvis.Y > 0 ? 1.f : -1.f;
        ExitCapsule = Character->GetActorLocation();
        bFromTop = true;
        UE_LOG(LogTemp, Display, TEXT("PALM_ENTERTOP id=%s side=%s feet_above_car_top=%.1f at=%.1f,%.1f,%.1f"), *ModelId, DoorSide < 0.f ? TEXT("L") : TEXT("R"), Feet - HullTop,
            ExitCapsule.X, ExitCapsule.Y, ExitCapsule.Z);
    }

    StandingOnActor = Source->GetComponentTransform().GetRelativeTransform(Character->GetActorTransform());
    BoardingStart = Source->GetComponentTransform().GetRelativeTransform(Model);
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

float APalmVehicle::BoardingDoorFraction(float IntoSeat) const
{
    float Today = DoorAngleFraction(IntoSeat, ApproachFraction);
    if (!PackRow && LowCockpit(ModelId))
    {
        const float Phase = (IntoSeat - ApproachFraction) / (1.f - ApproachFraction);
        Today = Ramp(IntoSeat, ApproachFraction * .56f, ApproachFraction + (1.f - ApproachFraction) * .16f)
            * (1.f - Ramp(Phase, .77f, 1.f));
    }
    if (ModelId==TEXT("Calima"))
    {
        // The lift controls its own acceleration. Get clear of the door
        // before the first foot crosses the sill, in either direction.
        const float Phase=(IntoSeat-ApproachFraction)/(1.f-ApproachFraction);
        return FMath::Clamp((Phase+.14f)/.405f,0.f,1.f)*FMath::Clamp((1.f-Phase)/.31f,0.f,1.f);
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
    return float(FVector2D(FMath::Max(FMath::Abs(Box.Min.X), FMath::Abs(Box.Max.X)), FMath::Max(FMath::Abs(Box.Min.Y), FMath::Abs(Box.Max.Y))).Size());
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
    const FSeat* Seat = FindSeat(ModelId);

    if (!Seat) return false;
    FExitAlwaysState Plan;
    float PlaceFromDoor = 0.f;
    if (!SelectDoor(Driver, Seat->Pelvis.Y > 0 ? 1.f : -1.f, ExitCapsule, DoorSide))
    {
        if (!ExitAlwaysOn()) return false;
        const auto* Capsule = Driver->GetCapsuleComponent();
        FExitProbe Probe;
        Probe.World = GetWorld();
        Probe.Car = this;
        Probe.Hero = Driver;
        Probe.Model = ModelRoot->GetComponentTransform();
        Probe.Body = FVector2D(Dimensions.X * .5, Dimensions.Y * .5);
        Probe.Hull = FVector2D(GetHullExtentOld().X, GetHullExtentOld().Y);
        Probe.Radius = Capsule->GetScaledCapsuleRadius();
        Probe.Half = Capsule->GetScaledCapsuleHalfHeight();
        Probe.TopZ = float(Hull->GetComponentLocation().Z + Hull->GetScaledBoxExtent().Z);
        Probe.RoofZ = FMath::Max(Probe.TopZ, Probe.TopZ + 19.f + float(Dimensions.Z) - 2.f * GroundOffset - 3.f);
        Probe.RoofX = float(Seat->Pelvis.X) - 20.f;
        const auto Floor = [this](const FVector& At, FHitResult& Hit) { return Surface(At, Hit); };

        struct FSide { float Side = 0.f; FVector Point = FVector::ZeroVector; bool bFloor = false; int32 Walkers = 0, Solid = 0; float Room = 0.f; bool bLift = true; };
        FSide Sides[2];
        const FCollisionQueryParams SolidQuery = ExitSolidQuery(Probe);
        for (int32 Index = 0; Index < 2; ++Index)
        {
            FSide& S = Sides[Index];
            S.Side = (Seat->Pelvis.Y > 0 ? 1.f : -1.f) * (Index == 0 ? 1.f : -1.f);
            const float Width = Dimensions.Y * .5f + Probe.Radius + (ModelId==TEXT("Calima") ? 27.f : 18.f);
            const float DoorX = Seat->bHasStand ? Seat->StandX : Road.bPalmettoPrototype ? 21.f : float(Seat->Pelvis.X) - 12.f;
            S.Point = Probe.Model.TransformPosition(FVector(DoorX, S.Side * Width, 0));
            FHitResult Ground;
            S.bLift = ModelId!=TEXT("Calima") || LiftRoom(*this,Driver,Probe.Model,S.Side);
            S.bFloor = Surface(S.Point, Ground) && Ground.ImpactNormal.Z >= .65f && FMath::Abs(Ground.ImpactPoint.Z - S.Point.Z) <= 75.f;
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
            if (Sides[Index].bLift && Sides[Index].bFloor && Sides[Index].Solid == 0 && Sides[Index].Walkers > 0) Take = Index;
        if (Take != INDEX_NONE)
        {
            Plan.Why = 1;
            Plan.DoorPoint = ExitCapsule = Sides[Take].Point;
        }
        else
        {

            const int32 More = Sides[1].bLift!=Sides[0].bLift ? int32(Sides[1].bLift) :
                Sides[1].Room > Sides[0].Room + 1.f ? 1 : 0;
            for (const int32 Index : {More, 1 - More})
            {
                FVector Place;
                if (!FindExitPlace(Probe, Floor, Sides[Index].Side, FVector2D(Probe.Model.InverseTransformPosition(Sides[Index].Point)), Place, Moved, Group)) continue;
                Take = Index;
                Plan.Why = 2;
                Plan.DoorPoint = Sides[Index].Point;
                Plan.DoorPoint.Z = Place.Z;
                ExitCapsule = Place;
                break;
            }
        }
        UE_LOG(LogTemp, Display, TEXT("PALM_EXITPLAN id=%s why=%s side=%s walkers=%d,%d solid=%d,%d floor=%d,%d room=%.0f,%.0f first=%s moved_cm=%.0f group=%d"), *ModelId,
            Take == INDEX_NONE ? TEXT("none") : Plan.Why == 1 ? TEXT("walkers") : TEXT("solid"), Take == INDEX_NONE ? TEXT("-") : Sides[Take].Side < 0.f ? TEXT("L") : TEXT("R"),
            Sides[0].Walkers, Sides[1].Walkers, Sides[0].Solid, Sides[1].Solid, Sides[0].bFloor ? 1 : 0, Sides[1].bFloor ? 1 : 0, Sides[0].Room, Sides[1].Room,
            Sides[0].Side < 0.f ? TEXT("L") : TEXT("R"), Moved, Group);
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
    Plan.Car = this;
    Plan.Began = GetWorld()->GetTimeSeconds();
    Plan.bFarPlace = Plan.Why == 2 && (PlaceFromDoor > 60.f || Plan.Where >= 2);
    if (ModelId==TEXT("Calima") && Plan.Why!=0 &&
        !LiftRoom(*this,Driver,ModelRoot->GetComponentTransform(),DoorSide))
    {
        // A low roof can stop both panels. Keep the emergency search and
        // its final placement check, but cut directly to the safe landing.
        // Never animate the driver sliding through a closed panel.
        Plan.DoorMax=0.f;
    }
    else if (Plan.bFarPlace && GPalmExitSlide != 0 && ModelId!=TEXT("Calima"))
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
    GExit = Plan;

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
        if (FHitResult Floor; ModelId==TEXT("Calima") && Rider && Rider->GetSkinnedAsset() &&
            Surface(DoorAt-FVector(0.,0.,Driver->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()),Floor))
        {
            const FReferenceSkeleton& Ref=Rider->GetSkinnedAsset()->GetRefSkeleton();
            const auto Joint=[&](const TCHAR* Name) { return CalimaTransfer::Held(Ref,StandingBones,Name).GetLocation(); };
            CalimaTransfer::Underfoot(Model,DoorSide,Floor.ImpactPoint.Z,[this](const FVector& At, FHitResult& Hit) { return Surface(At,Hit); });
            for (int Spot=0; Spot<2; ++Spot)
            {
                FTransform& Stance=Spot ? BoardingDoor : BoardingStart;
                CalimaTransfer::Raise[Spot][0]=CalimaTransfer::Raise[Spot][1]=0.;
                if (GExit.Where==0 && !GExit.bFarPlace)
                    CalimaTransfer::Settle(Stance,Model,Spot,Floor.ImpactPoint.Z,Joint,[this](const FVector& At, FHitResult& Hit) { return Surface(At,Hit); });
                else CalimaTransfer::Stand(Stance,Model,Floor.ImpactPoint.Z,CalimaTransfer::LowShoe(Ref,StandingBones),GExit.bFarPlace ? 60. : 12.);     // a far landing has a height of its own
            }
        }
        ApproachPoints = {BoardingStart.GetLocation(), BoardingDoor.GetLocation()};
        ApproachLength = FVector::Dist(ApproachPoints[0], ApproachPoints[1]);
        const bool Low = !PackRow && LowCockpit(ModelId);
        BoardingDuration = Low ? 2.16f : 1.22f;
        if (ModelId==TEXT("Calima")) BoardingDuration=GExit.DoorMax>0.f ? 3.04f : .42f;
        ApproachFraction = Low ? .24f : .19f;
        if (CalimaTransfer::Leaving) ApproachFraction = .14f;      // no steps to turn round in: only the door has to come home
        if (HasBoardingLegs())
        {
            PlanFootsteps();
            const float Across = FMath::Abs(BoardingSeat.GetLocation().Y - BoardingDoor.GetLocation().Y);
            BoardingDuration = 1.61f + FMath::Clamp((Across - 100.f) / 260.f, 0.f, .46f);
            ApproachFraction = .48f / BoardingDuration;
        }
    };
    LayOut();
    bool bByTheDoor = Plan.Why == 0 && FPalmBoardNewB::BeginOut(*this);
    if (!bByTheDoor && ModelId!=TEXT("Calima") && FPalmBoardNewB::TriesBothDoors())
    {
        // Among cars that have stopped all round his: either door does, his own first, before he gets out the old way.
        const FVector WasPlace = ExitCapsule;
        const float WasSide = DoorSide, Own = Seat->Pelvis.Y > 0 ? 1.f : -1.f;
        const float DoorX = Seat->bHasStand ? Seat->StandX : Road.bPalmettoPrototype ? 21.f : float(Seat->Pelvis.X) - 12.f;
        for (const float Side : {Own, -Own})
        {
            FHitResult Ground;
            const FVector Point = Model.TransformPosition(FVector(DoorX, Side * (Dimensions.Y * .5f + Driver->GetCapsuleComponent()->GetScaledCapsuleRadius() + (ModelId==TEXT("Calima") ? 27.f : 18.f)), 0.));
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
    const float Approach = Ramp(IntoSeat, 0.f, ApproachFraction);
    const float SeatPhase = FMath::Clamp((IntoSeat - ApproachFraction) / (1.f - ApproachFraction), 0.f, 1.f);
    const bool Steps = Lift && SeatPhase<=0.f && ApproachFraction>0.f && ApproachLength<=80.f;
    float Opening=BoardingDoorFraction(IntoSeat);
    if (Lift && BoardingPhase==EBoardingPhase::Exit) Opening=FMath::Min(Opening,GExit.DoorMax);
    SetDoorOpening(DoorSide,Opening);
    FTransform Root = Mix(BoardingStart, BoardingDoor, Approach);
    if (IntoSeat < ApproachFraction)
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
    if (!Steps && Approach > 0.f && Approach < 1.f && ApproachLength > 15.f)
    {
        const float Swing = FMath::Sin(Approach * ApproachLength * PI / 55.f) * FMath::Sin(Approach * PI);
        Twist(TEXT("thigh_l"), FVector::XAxisVector, Swing * 20.f);
        Twist(TEXT("thigh_r"), FVector::XAxisVector, -Swing * 20.f);
        Twist(TEXT("calf_l"), FVector::XAxisVector, -FMath::Max(0.f, Swing) * 22.f);
        Twist(TEXT("calf_r"), FVector::XAxisVector, -FMath::Max(0.f, -Swing) * 22.f);
    }
    const float Duck = Lift ? Ramp(SeatPhase,.12f,.365f)*(1.f-Ramp(SeatPhase,.55f,.77f)) : Low ? Ramp(SeatPhase, .04f, .37f) * (1.f - Ramp(SeatPhase, .61f, .89f)) : FMath::Sin(SeatPhase * PI);
    if (Duck > .001f)
    {
        Twist(TEXT("spine_01"), FVector::XAxisVector, -Duck * (Low ? 23.f : 15.f));
        if (Low) Twist(TEXT("neck_01"), FVector::XAxisVector, -Duck * 10.f);
    }
    const float OpenReach = Ramp(Approach, .42f, .96f) * (1.f - Ramp(SeatPhase, .04f, .55f));
    const float CloseReach = .80f * Ramp(SeatPhase, .48f, .68f) * (1.f - Ramp(SeatPhase, .81f, .98f));
    // The Scythe has a narrow cutout and a powered latch. Keep the hand
    // on the wheel as the panel comes home, clear of the outside skin.
    const bool PowerLatch = Low && ModelId == TEXT("Scythe");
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
    if (Steps) CalimaTransfer::Shuffle(Rider.Get(),Root,BoardingStart,BoardingDoor,DoorSide,IntoSeat/ApproachFraction);
    else if (Lift)
    {
        const double Curb=BoardingDoor.GetLocation().Z-CalimaTransfer::Tread+
            CalimaTransfer::LowShoe(Rider->GetSkinnedAsset()->GetRefSkeleton(),StandingBones);
        CalimaTransfer::Pose(Rider.Get(),Root,DoorSide,SeatPhase,FMath::Abs(Curb)<45. ? Curb : 0.,ApproachLength<=80.f,
            BoardingPhase!=EBoardingPhase::Enter && CalimaTransfer::Leaving,BoardingDoor,StandingBones);     // else he came from the roof
    }
    Rider->RefreshBoneTransforms();
    if (Lift && GPalmBoardWalkTrace)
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

bool APalmVehicle::AdvanceBoarding(float Dt)
{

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
        if (!BeginCarExit(SeatPC))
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
            SetActorTickEnabled(false);
            GExit = FExitAlwaysState();
            GBoardHold = FBoardHold();

            if (Character->GetAttachParentActor() == this)
            {
                Character->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
                if (bDead && !bEnterNow) Character->SetActorLocation(ExitCapsule, false, nullptr, ETeleportType::TeleportPhysics);
            }
            if (bFell) Character->SetActorLocationAndRotation(Fell.GetLocation(), Fell.GetRotation(), false, nullptr, ETeleportType::TeleportPhysics);
            Character->SetActorTickEnabled(bDriverTickWasEnabled);
            Character->SetActorHiddenInGame(false);
            Character->SetActorEnableCollision(true);

            if (!(bDead && GPalmRideEnd != 0) && Character->GetCharacterMovement()->MovementMode == MOVE_None) Character->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
            if (PC->GetPawn() != Character) PC->Possess(Character);
            Character->EnableInput(PC);
            if (auto* Hero = Cast<AGulfCharacter>(Character)) Hero->OnVehicleExit();
            PC->SetViewTarget(Character);
            return true;
        }
    }
    BoardingTime += FMath::Max(0.f, Dt);
    float Progress = GetBoardingProgress();

    const bool bExitAlways = BoardingPhase == EBoardingPhase::Exit && ExitAlwaysOn();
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
        Probe.Radius = Driver->GetCapsuleComponent()->GetScaledCapsuleRadius();
        Probe.Half = Driver->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
        Probe.TopZ = float(Hull->GetComponentLocation().Z + Hull->GetScaledBoxExtent().Z);
        Probe.RoofZ = FMath::Max(Probe.TopZ, Probe.TopZ + 19.f + float(Dimensions.Z) - 2.f * GroundOffset - 3.f);
        if (const FSeat* SeatRow = FindSeat(ModelId)) Probe.RoofX = float(SeatRow->Pelvis.X) - 20.f;
        if (GExit.Why == 1 || !DoorIsClear(Driver, ExitCapsule))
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
    const bool Enter = BoardingPhase == EBoardingPhase::Enter;
    const bool Return = BoardingPhase == EBoardingPhase::ReturnToSeat;
    float IntoSeat = (Enter || Return) ? Progress : 1.f - Progress;
    if (Rider && BoardingPhase == EBoardingPhase::Exit) FPalmBoardNewB::Drawn(*this, *Rider);

    const bool bLiftCut = bExitAlways && GExit.DoorMax==0.f && ModelId==TEXT("Calima");
    if (bLiftCut) IntoSeat=1.f;
    const bool bSolidExit = bExitAlways && GExit.Why == 2 && !bLiftCut;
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
    if (!bPlayedDoorOpen && !FPalmBoardNewB::HearsDoor(*this) && ((!PackRow && LowCockpit(ModelId)) ? BoardingDoorFraction(IntoSeat) : DoorAngleFraction(IntoSeat, ApproachFraction)) > .035f)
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
            const bool bBodyInside = GetWorld()->OverlapBlockingTestByChannel(Trunk, FQuat::Identity, ECC_Pawn,
                FCollisionShape::MakeCapsule(Probe.Radius * .85f, Probe.Half - 4.f), ExitSolidQuery(Probe));

            const bool bInside = bBodyInside || (GExit.DoorMax < 1.f && BoardingDoorFraction(IntoSeat) > GExit.DoorMax + .02f);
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
        PlayCue(TEXT("car_start"), .45f);
        SetEngine(true);
    }
    else
    {
        ACharacter* Character = Driver;
        int32 PlacedWhere = 0;
        bool bHoldView = false;
        if (bExitAlways)
        {

            const bool bPieceMoved = GPalmExitAlways >= 2 && GExit.Where == 1 && GExit.bFloorMoved;
            if (!DoorIsClear(Character, ExitCapsule) || bPieceMoved)
            {
                int32 Walkers = 0, Solid = 0, Group = 0;
                ExitBlockers(Probe, ExitCapsule, Walkers, Solid);
                FVector Place;
                float Moved = 0.f;
                const auto Floor = [this](const FVector& At, FHitResult& Hit) { return Surface(At, Hit); };
                bool bFound = FindExitPlace(Probe, Floor, DoorSide, FVector2D(Probe.Model.InverseTransformPosition(GExit.DoorPoint)), Place, Moved, Group);
                UE_LOG(LogTemp, Display, TEXT("PALM_EXITPLAN id=%s why=%s side=%s walkers=%d solid=%d at=end found=%d moved_cm=%.0f group=%d"), *ModelId,
                    Solid > 0 ? TEXT("solid") : TEXT("walkers"), DoorSide < 0.f ? TEXT("L") : TEXT("R"), Walkers, Solid, bFound ? 1 : 0, Moved, Group);
                if (bFound) GExit.Where = 0;
                else if (GPalmExitAlways >= 2)
                {

                    int32 Where = 0;
                    bool bOff = true;
                    const UPrimitiveComponent* On = nullptr;
                    float FloorZ = 0.f;
                    bFound = !bPieceMoved && FindRubblePlace(Probe, Floor, DoorSide, FVector2D(Probe.Model.InverseTransformPosition(GExit.DoorPoint)), ExitRubbleNear, Place, Moved, Where, On, FloorZ);
                    if (!bFound) bFound = FindCarTopPlace(Probe, Place, Where, bOff, On, FloorZ);
                    if (!bFound && !bPieceMoved) bFound = FindRubblePlace(Probe, Floor, DoorSide, FVector2D(Probe.Model.InverseTransformPosition(GExit.DoorPoint)), ExitReach, Place, Moved, Where, On, FloorZ);
                    UE_LOG(LogTemp, Display, TEXT("PALM_EXITPLAN2 id=%s where=%s at=end off=%d piece_moved=%d place=%.1f,%.1f,%.1f car_top=%.1f"), *ModelId,
                        bFound ? ExitWhereName(Where) : TEXT("none"), bOff ? 1 : 0, bPieceMoved ? 1 : 0, Place.X, Place.Y, Place.Z, Probe.TopZ);
                    if (!bFound && GPalmExitAlways >= 3)
                    {

                        FindLeastBadPlace(Probe, *ModelId, TEXT("end"), FVector2D(Probe.Model.InverseTransformPosition(GExit.DoorPoint)), Place, Moved, Where, On, FloorZ);
                        bFound = true;
                    }
                    if (bFound) { GExit.Where = Where; GExit.Floor = On; GExit.FloorZ = FloorZ; GExit.bFloorMoved = false; Solid = FMath::Max(Solid, 1); }
                }
                if (!bFound)
                {

                    BoardingPhase = EBoardingPhase::ReturnToSeat;
                    BoardingTime = 0.f;
                    GExit = FExitAlwaysState();
                    return true;
                }
                if (Solid > 0 || GExit.Why == 0) GExit.Why = Solid > 0 ? 2 : 1;
                ExitCapsule = Place;
            }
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
            PlacedWhere = GExit.Where;
            if (GExit.Slide >= 2) SetDoorOpening(DoorSide, 0.f);
            bHoldView = GExit.bFarPlace && GPalmExitSlide != 0;
            GExit = FExitAlwaysState();
        }
        if (PlacedWhere == 2 && GPalmExitAlways >= 2)
        {

            if (UBoxComponent* Old = GExitPlate.Get()) Old->DestroyComponent();
            UBoxComponent* Plate = NewObject<UBoxComponent>(this, MakeUniqueObjectName(this, UBoxComponent::StaticClass(), TEXT("ExitRoofPlate")));
            Plate->SetupAttachment(Hull);
            Plate->SetBoxExtent(FVector(55.f, GetHullExtentOld().Y, 2.f));
            Plate->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
            Plate->SetCollisionObjectType(ECC_WorldDynamic);
            Plate->SetCollisionResponseToAllChannels(ECR_Ignore);
            Plate->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
            Plate->SetGenerateOverlapEvents(false);
            Plate->SetCanEverAffectNavigation(false);
            Plate->RegisterComponent();
            const float Feet = float(ExitCapsule.Z) - Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - 4.f;
            Plate->SetWorldLocationAndRotation(FVector(ExitCapsule.X, ExitCapsule.Y, Feet - 2.f), FRotator(0, GetActorRotation().Yaw, 0));
            GExitPlate = Plate;
            GExitPlateHero = Character;
            GetWorldTimerManager().SetTimer(GExitPlateTimer, FTimerDelegate::CreateWeakLambda(this, [this]()
            {
                UBoxComponent* Now = GExitPlate.Get();
                const ACharacter* Who = GExitPlateHero.Get();
                bool bOn = false;
                if (Now && Who && !Driver)
                {
                    const FVector Rel = Now->GetComponentTransform().InverseTransformPosition(Who->GetActorLocation());
                    const float Reach = Who->GetCapsuleComponent()->GetScaledCapsuleRadius(), Tall = Who->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
                    bOn = FMath::Abs(Rel.X) < Now->GetUnscaledBoxExtent().X + Reach && FMath::Abs(Rel.Y) < Now->GetUnscaledBoxExtent().Y + Reach && Rel.Z > 0. && Rel.Z < Tall + 150.;
                }
                if (!bOn)
                {
                    if (Now) Now->DestroyComponent();
                    GExitPlate.Reset();
                    UE_LOG(LogTemp, Display, TEXT("PALM_EXITPLAN2 id=%s roof_plate=off"), *ModelId);
                    // Last on purpose: clearing the timer destroys this lambda and the this it captured.
                    GetWorldTimerManager().ClearTimer(GExitPlateTimer);
                }
            }), .2f, true);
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

        if (bLiftCut)
        {
            PC->SetViewTarget(Character);
            if (PC->PlayerCameraManager) PC->PlayerCameraManager->SetGameCameraCutThisFrame();
            UE_LOG(LogTemp,Display,TEXT("PALM_LIFT_ESCAPE closed=1 at=%s"),*Character->GetActorLocation().ToCompactString());
        }
        else if (bHoldView) PC->SetViewTargetWithBlend(Character, .22f, VTBlend_Linear, 0.f, true);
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
        SetActorTickEnabled(false);
        if (!FPalmBoardNewB::ShutOut(*this) && !bLiftCut) PlayCue(TEXT("car_door_close"));       // no door was opened for the cut
    }
    return true;
}

void APalmVehicle::EndPlay(const EEndPlayReason::Type Reason)
{
    if (Reason == EEndPlayReason::Destroyed && Kind == EPalmVehicleKind::Car && IsValid(Driver))
    {
        ACharacter* Character = Driver;
        Character->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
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
